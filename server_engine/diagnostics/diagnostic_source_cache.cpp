#include "diagnostic_source_cache.hpp"
#include <algorithm>
#include <stdexcept>
namespace cw::server {
diagnostic_file_id diagnostic_source_cache::add(std::filesystem::path p,std::string t){return add_snapshot(std::move(p),std::make_shared<const std::string>(std::move(t)));}
diagnostic_file_id diagnostic_source_cache::add_snapshot(std::filesystem::path p,std::shared_ptr<const std::string> t){
 if(!t) throw std::invalid_argument("null snapshot");
 for(const auto& f:files) if(f.text==t && f.path==p) return f.id;
 if(files.size()>=invalid_diagnostic_file_id || t->size()>=UINT32_MAX) throw std::length_error("source extent");
 diagnostic_source_file f{static_cast<uint32_t>(files.size()),std::move(p),std::move(t),{0}};
 for(size_t i=0;i<f.text->size();++i){auto c=(*f.text)[i]; if(c=='\r' && i+1<f.text->size() && (*f.text)[i+1]=='\n') ++i; else if(c!='\r' && c!='\n') continue; f.line_offsets.push_back(static_cast<uint32_t>(i+1));}
 files.push_back(std::move(f)); return files.back().id;
}
const diagnostic_source_file* diagnostic_source_cache::find(diagnostic_file_id id) const noexcept{return id<files.size()?&files[id]:nullptr;}
std::string_view diagnostic_source_cache::line_text(diagnostic_file_id id,uint32_t line) const noexcept{auto f=find(id); if(!f||!line||line>f->line_offsets.size())return {}; auto start=f->line_offsets[line-1]; auto end=line<f->line_offsets.size()?f->line_offsets[line]:f->text->size(); auto s=std::string_view(*f->text).substr(start,end-start); while(!s.empty()&&(s.back()=='\r'||s.back()=='\n'))s.remove_suffix(1);return s;}
diagnostic_location diagnostic_source_cache::locate(diagnostic_file_id id,size_t offset,size_t length) const{diagnostic_location r; r.file_id=id; auto f=find(id); if(!f){r.offset=static_cast<uint32_t>(std::min<size_t>(offset,UINT32_MAX));r.length=static_cast<uint32_t>(std::min<size_t>(length,UINT32_MAX));return r;} r.file=f->path; offset=std::min(offset,f->text->size());r.offset=static_cast<uint32_t>(offset);r.length=static_cast<uint32_t>(std::min(length,f->text->size()-offset));r.line=static_cast<uint32_t>(std::upper_bound(f->line_offsets.begin(),f->line_offsets.end(),r.offset)-f->line_offsets.begin());r.column=r.offset-f->line_offsets[r.line-1]+1;return r;}
size_t diagnostic_source_cache::same_line_range_length(const diagnostic_location& loc) const noexcept{auto s=line_text(loc.file_id,loc.line);auto col=loc.column?loc.column-1:0;return col<s.size()?std::min<size_t>(loc.length,s.size()-col):0;}
}

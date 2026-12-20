#pragma once

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable: 5030) // cw attributes
#endif

#ifdef __cplusplus
namespace cw {
    struct unconnected_reference {
        template<typename T>
        operator T& () const {
            static T value{};
            return value;
        }
    };

    inline constexpr unconnected_reference unconnected{};
}

using cw::unconnected;
#endif


using U_ANY     = void*;
using U_BOOL    = bool;
using U_BYTE    = uint8_t;
using U_SINT    = int8_t;
using U_USINT   = uint8_t;
using U_INT     = int16_t;
using U_UINT    = uint16_t;
using U_DINT    = int32_t;
using U_UDINT   = uint32_t;
using U_LINT    = int64_t;
using U_WORD    = uint16_t;
using U_DWORD   = uint32_t;
using U_REAL    = float;
using U_LREAL   = double;
using U_TIME    = uint64_t;
using U_DATE    = uint32_t;
using U_TOD     = uint32_t;
using U_DT      = uint64_t;
using U_STRING  = char[256];


struct U_DDT { };

static U_BOOL U_AlwaysActive = true;

struct U_BLOCK {
    char Name[32];
    U_UDINT& SectionOrder = unconnected;
    U_UDINT& ProgramOrder = unconnected;
    U_REAL ExecOrder = 0.0f;
    U_BOOL& Activation = U_AlwaysActive;
    U_BOOL& ParentActivation = U_AlwaysActive;
    U_BOOL INV_EN = false;    // Invert pin for EN
    U_BOOL& EN = unconnected;	    //INPUT BOOL - Input EN.
    U_BOOL INV_ENO = false;	// Invert pin for ENO
    U_BOOL ENO;	    //OUTPUT BOOL - Output ENO.

    int tick(void) { return -1; };
};

struct U_FB {
    U_UDINT SectionOrder = 0;
    U_UDINT ProgramOrder = 0;
    U_REAL ExecOrder = 0.0f;
    U_BOOL& Activation = U_AlwaysActive;
};

struct U_ST : U_BLOCK {
    U_FB& FB = unconnected;

#ifdef __cplusplus
    int tick(int (*call)(U_FB&)) {
        return call(FB);
    }
#endif
};

template<typename T>
struct U_ARRAY_REF {
    T* data = nullptr;
    U_DINT lower = 0;
    U_UDINT count = 0;

    uint32_t size() const noexcept { return count; }
    bool connected() const noexcept { return data != nullptr; }

#ifdef __cplusplus
    struct Element {
        T* address;

        operator T() const noexcept { return address ? *address : T{}; }

        Element& operator=(T value) noexcept {
            if (address) *address = value;
            return *this;
        }

        Element& operator=(const Element& other) noexcept {
            return *this = static_cast<T>(other);
        }
    };

    Element operator[](U_DINT index) noexcept {
        return {element_address(index)};
    }

    T operator[](U_DINT index) const noexcept {
        return Element{element_address(index)};
    }

private:
    T* element_address(U_DINT index) const noexcept {
        const auto offset = static_cast<U_LINT>(index) - lower;
        return data && offset >= 0 && offset < count ? data + offset : nullptr;
    }
#endif
};

template<typename T, int Count>
struct [[cw::index(values)]] U_ARRAY_DATA {
    T values[Count]{};
};

template<typename T, int Lower, int Upper>
struct U_ARRAY : U_ARRAY_DATA<T, Upper - Lower + 1> {
#ifdef __cplusplus
    static_assert(Upper >= Lower);
    U_ARRAY() = default;
    U_ARRAY(const T (&initial)[Upper - Lower + 1]) {
        for (int index = 0; index < Upper - Lower + 1; ++index)
            this->values[index] = initial[index];
    }
    T& operator[](int index) { return this->values[index - Lower]; }
    const T& operator[](int index) const { return this->values[index - Lower]; }
#endif
};

#ifdef _MSC_VER
#pragma warning(pop)
#endif

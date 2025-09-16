#pragma once

#include <array>
#include <memory>

#include <unistd.h>
#include <sys/sysctl.h>
#include <mach/mach_time.h>

#include <Hypervisor/Hypervisor.h>

#define check_hv_ex(code, fmt, ...) \
    if (auto __code = (code); __code != HV_SUCCESS) { \
        throw hv::exception{__code, "func: %s [%s:%d] failed; " fmt, __func__, __FILE_NAME__, __LINE__, ##__VA_ARGS__}; \
    }
#define check_hv(code) check_hv_ex(code, "")

namespace hv
{
    //! hv (api) exception
    struct exception : std::exception
    {
        exception(hv_return_t code, const char* desc_fmt = nullptr, ...) noexcept
            : _code{code}, _desc{}
        {
            snprintf(_desc, sizeof(_desc), "%s (%d)", hv_return_name(code), code);

            if (desc_fmt && *desc_fmt) {
                va_list list;
                va_start(list, desc_fmt);

                strcat(_desc, " - ");
                const auto len = strlen(_desc);
                vsnprintf(_desc + len, sizeof(_desc) - len, desc_fmt, list);
                va_end(list);
            }
        }

        exception(const exception& ex) noexcept { *this = ex; }
        exception& operator=(const exception& ex) noexcept
        {
            _code = ex._code;
            memcpy(_desc, ex._desc, sizeof(_desc));

            return *this;
        }

        inline hv_return_t code() const noexcept { return _code; }
        inline char const* what() const noexcept override { return _desc; }

    private:
        inline static const char* hv_return_name(hv_return_t code)
        {
            switch (code) {
                case HV_SUCCESS:
                    return "HV_SUCCESS";
                case HV_ERROR:
                    return "HV_ERROR";
                case HV_BUSY:
                    return "HV_BUSY";
                case HV_BAD_ARGUMENT:
                    return "HV_BAD_ARGUMENT";
                case HV_ILLEGAL_GUEST_STATE:
                    return "HV_ILLEGAL_GUEST_STATE";
                case HV_NO_RESOURCES:
                    return "HV_NO_RESOURCES";
                case HV_NO_DEVICE:
                    return "HV_NO_DEVICE";
                case HV_DENIED:
                    return "HV_DENIED";
                case HV_UNSUPPORTED:
                    return "HV_UNSUPPORTED";

                default:
                    return "HV_UNKNOWN";
            }
        }

        hv_return_t _code{};
        char _desc[1024]{};
    };

    struct sys_info_t
    {
        uint64_t tick_freq;
        uint64_t page_size;
    };

    inline const sys_info_t& sys_info() noexcept
    {
        const static auto get_sys_info = []
        {
            sys_info_t info{};

            decltype(info.page_size) page_size_val{};
            size_t len = sizeof(page_size_val);

            if (sysctlbyname("hw.pagesize", &page_size_val, &len, nullptr, 0) == 0) {
                if (len == sizeof(info.page_size)) {
                    info.page_size = page_size_val;
                }
            }

            decltype(info.tick_freq) tick_freq_val{};
            len = sizeof(tick_freq_val);

            if (sysctlbyname("hw.tbfrequency", &tick_freq_val, &len, nullptr, 0) == 0) {
                if (len == sizeof(info.tick_freq)) {
                    info.tick_freq = tick_freq_val;
                }
            }

            return info;
        };

        const static sys_info_t info{get_sys_info()};
        return info;
    }

    template <typename RT>
    struct reg_t {
        RT id;
        const char* name;
    };

    // base registers
    using base_reg_t = reg_t<hv_reg_t>;
    constexpr auto base_regs = std::array{
        base_reg_t{ HV_REG_X0, "  X0" }, base_reg_t{ HV_REG_X1, "  X1" },
        base_reg_t{ HV_REG_X2, "  X2" }, base_reg_t{ HV_REG_X3, "  X3" },
        base_reg_t{ HV_REG_X4, "  X4" }, base_reg_t{ HV_REG_X5, "  X5" },
        base_reg_t{ HV_REG_X6, "  X6" }, base_reg_t{ HV_REG_X7, "  X7" },
        base_reg_t{ HV_REG_X8, "  X8" }, base_reg_t{ HV_REG_X9, "  X9" },

        base_reg_t{ HV_REG_X10, " X10" }, base_reg_t{ HV_REG_X11, " X11" },
        base_reg_t{ HV_REG_X12, " X12" }, base_reg_t{ HV_REG_X13, " X13" },
        base_reg_t{ HV_REG_X14, " X14" }, base_reg_t{ HV_REG_X15, " X15" },
        base_reg_t{ HV_REG_X16, " X16" }, base_reg_t{ HV_REG_X17, " X17" },
        base_reg_t{ HV_REG_X18, " X18" }, base_reg_t{ HV_REG_X19, " X19" },

        base_reg_t{ HV_REG_X20, " X20" }, base_reg_t{ HV_REG_X21, " X21" },
        base_reg_t{ HV_REG_X22, " X22" }, base_reg_t{ HV_REG_X23, " X23" },
        base_reg_t{ HV_REG_X24, " X24" }, base_reg_t{ HV_REG_X25, " X25" },
        base_reg_t{ HV_REG_X26, " X26" }, base_reg_t{ HV_REG_X27, " X27" },
        base_reg_t{ HV_REG_X28, " X28" }, base_reg_t{ HV_REG_FP, "  FP" },
        base_reg_t{ HV_REG_LR, "  LR" },

        base_reg_t{ HV_REG_PC, "  PC" }, base_reg_t{ HV_REG_CPSR, "CPSR" },
    };
    constexpr size_t base_regs_count = base_regs.size();

    // system registers
    using sys_reg_t = reg_t<hv_sys_reg_t>;
    constexpr auto sys_regs = std::array{
        // EL1 exception registers
        sys_reg_t{ HV_SYS_REG_ELR_EL1, " ELR_EL1" },
        sys_reg_t{ HV_SYS_REG_SPSR_EL1, "SPSR_EL1" },
        sys_reg_t{ HV_SYS_REG_ESR_EL1, " ESR_EL1" },

        // EL1/0 stack pointers
        sys_reg_t{ HV_SYS_REG_SP_EL1, "  SP_EL1" },
        sys_reg_t{ HV_SYS_REG_SP_EL0, "  SP_EL0" },
    };
    constexpr size_t sys_regs_count = sys_regs.size();

    struct bit_slice_t
    {
        uint8_t from;
        uint8_t to;
    };

    // M3_0 (in EL1/EL2)
    // M[3:2]   - Exception Level
    // M[1]     - Reserved (0)
    // M[0]     - Stack Pointer Selection
    enum cpsr_m3_0_elx_t
    {
        // normal user mode
        cpsr_m3_0_el0 = 0,

        cpsr_m3_0_el1_sp0 = 0b0100,
        cpsr_m3_0_el1_sp1 = 0b0101,
        cpsr_m3_0_el2_sp0 = 0b1000,
        cpsr_m3_0_el2_sp2 = 0b1001,
    };

    using bits_reg_t = reg_t<bit_slice_t>;
    constexpr auto cpsr_bregs = std::array{
        bits_reg_t{{0, 3},    "M3_0"},
        bits_reg_t{{4, 4},    "M4"},
        bits_reg_t{{6, 6},    "F"},
        bits_reg_t{{7, 7},    "I"},
        bits_reg_t{{8, 8},    "A"},
        bits_reg_t{{9, 9},    "D"},
        bits_reg_t{{10, 11},  "BTYPE"},
        bits_reg_t{{12, 12},  "SSBS"},
        bits_reg_t{{13, 13},  "ALLINT"},
        bits_reg_t{{20, 20},  "IL"},
        bits_reg_t{{21, 21},  "SS"},
        bits_reg_t{{22, 22},  "PAN"},
        bits_reg_t{{23, 23},  "UAO"},
        bits_reg_t{{24, 24},  "DIT"},
        bits_reg_t{{25, 25},  "TCO"},
        bits_reg_t{{28, 28},  "V"},
        bits_reg_t{{29, 29},  "C"},
        bits_reg_t{{30, 30},  "Z"},
        bits_reg_t{{31, 31},  "N"},
     };
    constexpr size_t cpsr_bregs_count = cpsr_bregs.size();

    template <size_t size>
    using bits_regs_t = std::array<bits_reg_t, size>;

    template <size_t size>
    inline constexpr auto bits_regs_vals(const bits_regs_t<size>& bregs, uint64_t value)
    {
        std::array<uint64_t, size> vals{};
        for (size_t n = 0; n < bregs.size(); n++) {
            const auto mask = (1 << (bregs[n].id.to - bregs[n].id.from + 1)) - 1;
            const auto val = (value >> bregs[n].id.from);

            vals[n] = (val & mask);
        }
        return vals;
    }
    inline constexpr auto cpsr_brvals(uint64_t value)
    {
        return bits_regs_vals(cpsr_bregs, value);
    }

    //! vcpu exits
    struct vcpu_exit_t {
        hv_exit_reason_t id;
        const char* name;
    };

    constexpr auto vcpu_exits = std::array{
        vcpu_exit_t{ HV_EXIT_REASON_CANCELED, "STOPPED" },
        vcpu_exit_t{ HV_EXIT_REASON_EXCEPTION, "EXCEPTION" },
        vcpu_exit_t{ HV_EXIT_REASON_VTIMER_ACTIVATED, "VTIMER" },
        vcpu_exit_t{ HV_EXIT_REASON_UNKNOWN, "UNKNOWN" },
    };
    constexpr size_t vcpu_exits_count = vcpu_exits.size();

    inline constexpr vcpu_exit_t vcpu_exit(hv_exit_reason_t reason) noexcept
    {
        for (size_t n = 0; n < vcpu_exits_count - 1; n++) {
            if (vcpu_exits[n].id == reason) {
                return vcpu_exits[n];
            }
        }
        return { reason, "UNKNOWN" };
    }

    // check exits
    static_assert(vcpu_exit(HV_EXIT_REASON_EXCEPTION).id == HV_EXIT_REASON_EXCEPTION, "hv exit check (exception)");

    struct esyn_class_t
    {
        const char* name;
        uint8_t value;
    };

    //! exception classes (EC -> ESR_ELx)
    constexpr auto esyn_classes = std::array{
        esyn_class_t{"EC_UNCATEGORIZED", 0x00},
        esyn_class_t{"EC_WFX_TRAP", 0x01},
        esyn_class_t{"EC_CP15RTTRAP", 0x03},
        esyn_class_t{"EC_CP15RRTTRAP", 0x04},
        esyn_class_t{"EC_CP14RTTRAP", 0x05},
        esyn_class_t{"EC_CP14DTTRAP", 0x06},
        esyn_class_t{"EC_ADVSIMDFPACCESSTRAP", 0x07},
        esyn_class_t{"EC_FPIDTRAP", 0x08},
        esyn_class_t{"EC_PACTRAP", 0x09},
        esyn_class_t{"EC_BXJTRAP", 0x0a},
        esyn_class_t{"EC_CP14RRTTRAP", 0x0c},
        esyn_class_t{"EC_BTITRAP", 0x0d},
        esyn_class_t{"EC_ILLEGALSTATE", 0x0e},
        esyn_class_t{"EC_AA32_SVC", 0x11},
        esyn_class_t{"EC_AA32_HVC", 0x12},
        esyn_class_t{"EC_AA32_SMC", 0x13},
        esyn_class_t{"EC_AA64_SVC", 0x15},
        esyn_class_t{"EC_AA64_HVC", 0x16},
        esyn_class_t{"EC_AA64_SMC", 0x17},
        esyn_class_t{"EC_SYSTEMREGISTERTRAP", 0x18},
        esyn_class_t{"EC_SVEACCESSTRAP", 0x19},
        esyn_class_t{"EC_ERETTRAP", 0x1a},
        esyn_class_t{"EC_PACFAIL", 0x1c},
        esyn_class_t{"EC_SMETRAP", 0x1d},
        esyn_class_t{"EC_GPC", 0x1e},
        esyn_class_t{"EC_INSNABORT", 0x20},
        esyn_class_t{"EC_INSNABORT_SAME_EL", 0x21},
        esyn_class_t{"EC_PCALIGNMENT", 0x22},
        esyn_class_t{"EC_DATAABORT", 0x24},
        esyn_class_t{"EC_DATAABORT_SAME_EL", 0x25},
        esyn_class_t{"EC_SPALIGNMENT", 0x26},
        esyn_class_t{"EC_MOP", 0x27},
        esyn_class_t{"EC_AA32_FPTRAP", 0x28},
        esyn_class_t{"EC_AA64_FPTRAP", 0x2c},
        esyn_class_t{"EC_SERROR", 0x2f},
        esyn_class_t{"EC_BREAKPOINT", 0x30},
        esyn_class_t{"EC_BREAKPOINT_SAME_EL", 0x31},
        esyn_class_t{"EC_SOFTWARESTEP", 0x32},
        esyn_class_t{"EC_SOFTWARESTEP_SAME_EL", 0x33},
        esyn_class_t{"EC_WATCHPOINT", 0x34},
        esyn_class_t{"EC_WATCHPOINT_SAME_EL", 0x35},
        esyn_class_t{"EC_AA32_BKPT", 0x38},
        esyn_class_t{"EC_VECTORCATCH", 0x3a},
        esyn_class_t{"EC_AA64_BKPT", 0x3c},
    };

    inline constexpr esyn_class_t esyn_class(uint64_t esr)
    {
        constexpr uint32_t esyn_class_shift = 26u;
        const auto val = static_cast<uint8_t>((static_cast<uint32_t>(-1) & esr) >> esyn_class_shift);
        const auto idx = std::min<size_t>(val + 1, esyn_classes.size());

        for (size_t n = idx; n > 0; n--) {
            if (esyn_classes[n - 1].value == val) {
                return esyn_classes[n - 1];
            }
        }

        return { "EC_UNKNOWN", val };
    }

    // check esyn classes
    static_assert(esyn_class(0x00 << 26).value == 0x00, "esyn class check (00)");
    static_assert(esyn_class(0x3c << 26).value == 0x3c, "esyn class check (3c)");
    static_assert(esyn_class(0x3f << 26).value == 0x3f, "esyn class check (3f)");

    //! vm memory
    std::shared_ptr<void> vm_alloc(hv_ipa_t ipa, size_t size, hv_memory_flags_t flags)
    {
        void* p;
        check_hv(hv_vm_allocate(&p, size, HV_ALLOCATE_DEFAULT));

        if (const auto hv_r = hv_vm_map(p, ipa, size, flags); hv_r != HV_SUCCESS) {
            hv_vm_deallocate(p, size);
            check_hv(hv_r);
        }

        return {
            p,
            [p, size](auto*) {
                hv_vm_deallocate(p, size);
            }
        };
    }

    struct vm_memory_t
    {
        const size_t size;
        const uint64_t ipa;

        vm_memory_t(size_t s, hv_ipa_t a) noexcept : size{s}, ipa{a} {}
        inline uint8_t* addr() const noexcept { return reinterpret_cast<uint8_t*>(_addr.get()); }

        void map(hv_memory_flags_t flags)
        {
            if (!_addr) {
                _addr = vm_alloc(ipa, size, flags);
            }
        }

        void unmap() noexcept
        {
            _addr = nullptr;
        }

    private:
        std::shared_ptr<void> _addr;
    };

    inline hv::vm_memory_t vm_map_memory(size_t size, hv_ipa_t ipa, hv_memory_flags_t flags)
    {
        hv::vm_memory_t memory{size, ipa};

        memory.map(flags);
        return memory;
    }

    template <typename T>
    using hv_config_ptr_t = std::unique_ptr<std::remove_pointer_t<T>, decltype(::os_release)*>;

    using hv_vm_config_ptr_t = hv_config_ptr_t<hv_vm_config_t>;
    inline auto vm_config_create() { return hv_vm_config_ptr_t{hv_vm_config_create(), os_release}; }


    using hv_gic_config_ptr_t = hv_config_ptr_t<hv_gic_config_t>;
    inline auto gic_config_create()
    {
        if (__builtin_available(macOS 15, *)) {
            return hv_gic_config_ptr_t{hv_gic_config_create(), os_release};
        }
        return hv_gic_config_ptr_t{nullptr, os_release};
    }

    //! vcpu
    struct vcpu_t
    {
        vcpu_t() = default;
        vcpu_t(const vcpu_t&) = delete;
        vcpu_t& operator =(const vcpu_t&) = delete;
        ~vcpu_t() { destroy(); }

        void create()
        {
            if (!_vcpu) {
                hv_vcpu_t vcpu;
                check_hv(hv_vcpu_create(&vcpu, &_vcpu_exit, nullptr));
                _vcpu = vcpu;
            }
        }

        inline void set_reg(hv_reg_t reg, uint64_t val) const
        {
            check_hv(hv_vcpu_set_reg(*this, reg, val));
        }
        inline uint64_t get_reg(hv_reg_t reg) const
        {
            uint64_t val;
            check_hv(hv_vcpu_get_reg(*this, reg, &val));
            return val;
        }

        inline void vtimer_mask(bool masked) const
        {
            check_hv(hv_vcpu_set_vtimer_mask(*this, masked));
        }

        inline void trap_debug_exceptions(bool trap) const
        {
            check_hv(hv_vcpu_set_trap_debug_exceptions(*this, trap));
        }

        inline void set_sys_reg(hv_sys_reg_t reg, uint64_t val) const
        {
            check_hv(hv_vcpu_set_sys_reg(*this, reg, val));
        }
        inline uint64_t get_sys_reg(hv_sys_reg_t reg) const
        {
            uint64_t val;
            check_hv(hv_vcpu_get_sys_reg(*this, reg, &val));
            return val;
        }
        inline uint64_t exec_ticks()
        {
            uint64_t val;
            check_hv(hv_vcpu_get_exec_time(*this, &val));
            return val;
        }

        void run() const { check_hv(hv_vcpu_run(_vcpu.value())); }

        void stop() const noexcept
        {
            auto vcpu = _vcpu.value();
            hv_vcpus_exit(&vcpu, 1);
        }

        void destroy() noexcept
        {
            if (_vcpu) {
                hv_vcpu_destroy(_vcpu.value());

                _vcpu = std::nullopt;
                _vcpu_exit = nullptr;
            }
        }

        operator hv_vcpu_t() const noexcept { return _vcpu.value(); }
        explicit operator bool() const noexcept { return static_cast<bool>(_vcpu); }

        const hv_vcpu_exit_t* exit() const noexcept { return _vcpu_exit; }

    private:
        std::optional<hv_vcpu_t> _vcpu;
        hv_vcpu_exit_t *_vcpu_exit{};
    };
}

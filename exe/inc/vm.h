#pragma once

#include "hv_defs.h"
#include <map>

namespace vm
{
    struct vm_t
    {
        vm_t(bool el2 = false) : _vmc{hv::vm_config_create()}
        {
            if (el2) {
                bool el2_supported{false};
                if (__builtin_available(macOS 15, *)) {
                    if ((hv_vm_config_get_el2_supported(&el2_supported) == HV_SUCCESS) && el2_supported) {
                        check_hv(hv_vm_config_set_el2_enabled(_vmc.get(), true));
                    }
                }
            }
            check_hv(hv_vm_create(_vmc.get()));
        }
        ~vm_t() { destroy(); }

        vm_t(const vm_t&) = delete;
        vm_t& operator =(const vm_t&) = delete;

        void map_memory(size_t size, hv_ipa_t ipa, hv_memory_flags_t flags)
        {
            hv::vm_memory_t memory{size, ipa};
            memory.map(flags);

            // save mapping into memory map
            _mmap.emplace(ipa, std::make_pair(memory, flags));
        }

        constexpr static auto exec_map_flags = HV_MEMORY_READ | HV_MEMORY_EXEC;
        constexpr static auto data_map_flags = HV_MEMORY_READ | HV_MEMORY_WRITE;

        inline void map_exec_memory(size_t size, hv_ipa_t ipa) { map_memory(size, ipa, exec_map_flags); }
        inline void map_data_memory(size_t size, hv_ipa_t ipa) { map_memory(size, ipa, data_map_flags); }

        using memory_t = std::pair<hv::vm_memory_t, hv_memory_flags_t>;
        std::optional<memory_t> ipa_lookup(hv_ipa_t ipa) const
        {
            auto x = _mmap.lower_bound(ipa);
            if (x == _mmap.end()) {
                if (_mmap.size() > 0) {
                    x--;
                }
            } else if (x->first > ipa) {
                if (x != _mmap.begin()) {
                    x--;
                } else {
                    return std::nullopt;
                }
            } else if (x->first < ipa) {
                return std::nullopt;
            }

            if (x != _mmap.end()) {
                const auto& [m_ipa, m] = *x;
                if (ipa >= m_ipa && ipa < (m_ipa + m.first.size)) {
                    return x->second;
                }
            }

            return std::nullopt;
        }

        inline std::optional<uint32_t> opcode(uint64_t pc_ipa) const
        {
            if (const auto x = ipa_lookup(pc_ipa); x && ((pc_ipa + 4) <= x->first.ipa + x->first.size)) {
                return *reinterpret_cast<const uint32_t*>(x->first.addr() + (pc_ipa - x->first.ipa));
            }
            return std::nullopt;
        }

        void destroy() noexcept
        {
            if (_vmc) {
                hv_vm_destroy();
                _vmc.reset();
            }
        }

    private:
        hv::hv_vm_config_ptr_t _vmc;
        std::map<hv_ipa_t, memory_t> _mmap;
    };
}

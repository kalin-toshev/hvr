#pragma once

#include "hv_defs.h"

#include <thread>
#include <variant>

#include <unistd.h>
#include <signal.h>

namespace vm
{
    enum class cpu_cmd_t : uint8_t
    {
        run = 1,
        step,
        pause,
    };

    enum class cpu_state_t : uint8_t
    {
        initial = 0,

        ready,
        paused,
        running,
        exiting,
        done,

        failed = 0xff,
    };

    template <cpu_state_t state>
    constexpr const char* cpu_state_name() noexcept
    {
        if constexpr(state == cpu_state_t::failed) {
            return "FAILED";
        } else if constexpr(state == cpu_state_t::initial) {
            return "INITIAL";
        } else if constexpr(state == cpu_state_t::paused) {
            return "PAUSED";
        } else if constexpr(state == cpu_state_t::ready) {
            return "READY";
        } else if constexpr(state == cpu_state_t::running) {
            return "RUNNING";
        } else if constexpr(state == cpu_state_t::exiting) {
            return "EXITING";
        } else if constexpr(state == cpu_state_t::done) {
            return "DONE";
        } else {
            static_assert(false, "Unknown CPU state");
        }
    }

    struct cpu_t
    {
        template <cpu_state_t state>
        struct state_value_t
        {
            constexpr static auto name = cpu_state_name<state>();
            constexpr static auto value = state;
        };

        template <cpu_state_t state>
        struct state_case_t : state_value_t<state> {};

        template <>
        struct state_case_t<cpu_state_t::failed> : state_value_t<cpu_state_t::failed>
        {
            state_case_t(const char* r) noexcept
            {
                strlcpy(reason, r, sizeof(reason));
            }
            char reason[1024];
        };

        //! cpu states
        using initial_state_t = state_case_t<cpu_state_t::initial>;
        using ready_state_t = state_case_t<cpu_state_t::ready>;
        using paused_state_t = state_case_t<cpu_state_t::paused>;
        using running_state_t = state_case_t<cpu_state_t::running>;
        using exiting_state_t = state_case_t<cpu_state_t::exiting>;
        using done_state_t = state_case_t<cpu_state_t::done>;
        using failed_state_t = state_case_t<cpu_state_t::failed>;

        using state_t = std::variant<
            initial_state_t,
            ready_state_t, paused_state_t, running_state_t,
            exiting_state_t, done_state_t,
            failed_state_t
            >;

        struct regs_t
        {
            void set(const hv::vcpu_t& cpu)
            {
                for (size_t x = 0; x < sys.size(); x++) {
                    sys[x] = cpu.get_sys_reg(hv::sys_regs[x].id);
                }

                for (size_t x = 0; x < base.size(); x++) {
                    base[x] = cpu.get_reg(hv::base_regs[x].id);
                }
            }

            std::array<uint64_t, hv::sys_regs_count> sys;
            std::array<uint64_t, hv::base_regs_count> base;
        };

        //! cpu options
        struct options_t
        {
            // CPU number
            int64_t number{0};

            // exec/stack ipa
            hv_ipa_t exec_ipa{0};
            hv_ipa_t stack_top_ipa{0};

            // EL on entry
            int64_t entry_el{1};
        };

        template <typename... A>
        cpu_t(A&& ...opts) : _opts{std::forward<A>(opts)...} {}

        ~cpu_t()
        {
            exit();

            std::scoped_lock lock{_mtx};
            if (_cpu_thr.joinable()) {
                _cpu_thr.join();
            }
        }

        bool init()
        {
            std::unique_lock lock{_mtx};
            if (current_state() == cpu_state_t::initial) {
                _cpu_thr = std::thread([this] {
                    sig_block();
                    try {
                        run();
                        set_state<cpu_state_t::done>();
                    } catch (const std::exception& ex) {
                        set_state<cpu_state_t::failed>({ex.what()});
                    }
                });

                // wait for state transition
                while (current_state() == cpu_state_t::initial) {
                    _cv.wait(lock);
                }

                return (current_state() == cpu_state_t::ready);
            }
            return false;
        }

        struct snap_t
        {
            uint32_t cpu;
            uint64_t ticks;
            state_t state;
            regs_t regs;

            uint64_t exits;
            std::optional<hv_vcpu_exit_t> exit;
        };

        inline snap_t snap() const noexcept
        {
            std::scoped_lock lock{_mtx};

            return {static_cast<uint32_t>(_opts.number), _ticks, _state, _regs, _exits, _exit};
        }

        bool control(cpu_cmd_t cmd) noexcept
        {
            // software step is not supported in EL2
            if (_opts.entry_el > 1 && cmd == cpu_cmd_t::step) {
                return false;
            }

            std::optional<uint64_t> exits;
            {
                std::scoped_lock lock{_mtx};
                if (!_cmd) {
                    const auto state = current_state();
                    if (cmd == cpu_cmd_t::pause) {
                        if (state == cpu_state_t::running) {
                            exits = _exits;
                            _cpu.stop();
                        }
                    } else if (cmd == cpu_cmd_t::run || cmd == cpu_cmd_t::step) {
                        if (state == cpu_state_t::paused || state == cpu_state_t::ready) {
                            exits = _exits;
                        }
                    }
                }

                if (exits) {
                    _cmd = cmd;
                }
            }

            if (exits) {
                _cv.notify_all();

                // wait for state change
                std::unique_lock lock{_mtx};
                while (_cmd && (exits.value() == _exits) && (current_state() < cpu_state_t::exiting)) {
                    _cv.wait(lock);
                }
            }
            return static_cast<bool>(exits);
        }

        void exit() noexcept
        {
            {
                std::scoped_lock lock{_mtx};
                const auto state = current_state();

                if (state > cpu_state_t::initial && state < cpu_state_t::exiting) {
                    if (_cpu) {
                        _cpu.stop();
                    }

                    _state = exiting_state_t{};
                } else if (state == cpu_state_t::initial) {
                    _state = done_state_t{};
                }
            }
            _cv.notify_all();
            {
                // wait for done state
                std::unique_lock lock{_mtx};
                while (current_state() != cpu_state_t::done) {
                    _cv.wait(lock);
                }
            }
        }

    private:
        inline void sig_block()
        {
            sigset_t block_mask{};
            sigfillset(&block_mask);

            pthread_sigmask(SIG_BLOCK, &block_mask, nullptr);
        }

        void set_software_step(bool step)
        {
            // PSTATE.SS
            auto cpsr = _cpu.get_reg(HV_REG_CPSR);
            if (step) {
                cpsr |= 0x200000;
            } else {
                cpsr &= ~0x200000;
            }
            _cpu.set_reg(HV_REG_CPSR, cpsr);

            // MDSCR_EL1.SS, MDSCR_EL1.KDE
            auto mdscr_el1 = _cpu.get_sys_reg(HV_SYS_REG_MDSCR_EL1);
            if (step) {
                mdscr_el1 |= 0x2001;
            } else {
                mdscr_el1 &= ~0x2001;
            }
            _cpu.set_sys_reg(HV_SYS_REG_MDSCR_EL1, mdscr_el1);
        }

        void run()
        {
            _cpu.create();
            _cpu.set_reg(HV_REG_PC, _opts.exec_ipa);

            uint8_t entry_el{4};
            switch (_opts.entry_el) {
                case 0:
                    entry_el = 0;
                    break;
                case 2:
                    entry_el = 8;
                    break;
            }
            // DAIF(1111), EL0/EL1/EL2
            _cpu.set_reg(HV_REG_CPSR, 0x3c0 | entry_el);

            // stack memory
            _cpu.set_sys_reg(HV_SYS_REG_SP_EL0, _opts.stack_top_ipa);

            // trap debug exceptions
            _cpu.trap_debug_exceptions(true);

            // disables traps for floating-point and SIMD instructions (EL0, EL1)
            const auto cpacr_el1 = _cpu.get_sys_reg(HV_SYS_REG_CPACR_EL1);
            // Set the FPEN field (bits [21:20]) to 0b11
            // This disables traps for floating-point and SIMD instructions
            // from both EL0 and EL1.
            _cpu.set_sys_reg(HV_SYS_REG_CPACR_EL1, (cpacr_el1 | (0b11 << 20)));

#if ENABLE_VTIMER
            // enable timer (100ms)
            _cpu.set_sys_reg(HV_SYS_REG_CNTV_CTL_EL0, 1);
            const auto tick_freq = hv::sys_info().tick_freq;
            _cpu.set_sys_reg(HV_SYS_REG_CNTV_CVAL_EL0, mach_absolute_time() + tick_freq / 10);
#endif // ENABLE_VTIMER

             // signal cpu ready
            set_state<cpu_state_t::ready>();
            bool notify{false};

            for (;;) {
                if (notify) {
                    _cv.notify_all();
                    notify = false;
                }

                std::unique_lock lock{_mtx};
                const auto state = current_state();

                // check for exit
                if (state >= cpu_state_t::exiting) {
                    break;
                } else if (state < cpu_state_t::running) {
                    // wait for command or exit request
                    while (!_cmd && current_state() < cpu_state_t::exiting) {
                        _cv.wait(lock);
                    }

                    // check for exit
                    if (current_state() >= cpu_state_t::exiting) {
                        break;
                    } else if (_cmd) {
                        if (_cmd == cpu_cmd_t::step || _cmd == cpu_cmd_t::run) {
                            const auto cmd = std::exchange(_cmd, std::nullopt);
                            set_software_step(cmd == cpu_cmd_t::step);
                            if (cmd == cpu_cmd_t::run) {
                                _state = running_state_t{};

                                notify = true;
                                continue;
                            }
                        }
                    }
                } else {
                    // running state - check for pause command
                    const auto cmd = std::exchange(_cmd, std::nullopt);
                    if (cmd == cpu_cmd_t::pause) {
                        _state = paused_state_t{};

                        notify = true;
                        continue;
                    }
                }

#if ENABLE_VTIMER
                // set timer
                _cpu.vtimer_mask(false);
                _cpu.set_sys_reg(HV_SYS_REG_CNTV_CVAL_EL0, mach_absolute_time() + tick_freq / 10);
#endif // ENABLE_VTIMER
                _exit = std::nullopt;

                lock.unlock();
                _cpu.run();
                lock.lock();

                _exits += 1;
                _exit = *_cpu.exit();
                snap_cpu();

                const auto reason = _cpu.exit()->reason;
                if (reason == HV_EXIT_REASON_UNKNOWN) {
                    break;
                } else if (reason == HV_EXIT_REASON_EXCEPTION) {
                    if (state < cpu_state_t::exiting) {
                        _state = paused_state_t{};
                    }
                    kill(getpid(), SIGINT);
                    notify = true;
                }
            }
        }

        inline cpu_state_t current_state() const
        {
            return std::visit([](const auto& x) { return x.value; }, _state);
        }

        template <cpu_state_t state>
        inline void set_state(state_case_t<state> sv = {})
        {
            {
                std::scoped_lock lock{_mtx};

                _state = sv;
                if (_cpu) {
                    snap_cpu();
                }
            }
            _cv.notify_all();
        }

        inline void snap_cpu()
        {
            _ticks = _cpu.exec_ticks();
            _regs.set(_cpu);
        }

        // options
        const options_t _opts;

        mutable std::mutex _mtx;
        std::condition_variable _cv;
        std::thread _cpu_thr;

        state_t _state;
        regs_t _regs{};

        uint64_t _exits{0};
        uint64_t _ticks{0};
        std::optional<hv_vcpu_exit_t> _exit;
        std::optional<cpu_cmd_t> _cmd;
        hv::vcpu_t _cpu;
    };
}

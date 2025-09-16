#include "vm.h"
#include "vm_cpu.h"

#include "a64_dasm.h"
#include <curses.h>

#include <getopt.h>
#include <fstream>
#include <iostream>

#include <sys/kdebug.h>
#define HV_APP_SUBCLASS         0x66
#define HV_APP_EVENT_CODE(x)    KDBG_EVENTID(DBG_APPS/*0x21*/, HV_APP_SUBCLASS, x)

__BEGIN_DECLS
    int kdebug_trace(uint32_t debugid, uint64_t arg1, uint64_t arg2,
                     uint64_t arg3, uint64_t arg4);
__END_DECLS

namespace
{
    using namespace std::literals;

    // vm memory regions
    constexpr size_t _64mb = 64ull * 1024 * 1024;

    inline void move_ry(int dy, int x, const WINDOW* w = stdscr)
    {
        move(getcury(w) + dy, x);
    }

    template <typename RT, size_t size, typename VT = uint64_t>
    inline void dump_regs(const std::array<hv::reg_t<RT>, size>& regs,
                          const std::array<VT, size>& vals, const std::array<VT, size>* p_vals,
                          size_t regs_per_line = 4)
    {
        move_ry(1, 1);
        const static auto out_reg = [](const auto& reg, auto val, auto p_val, size_t m)
        {
            if (m > 0) printw("\t");
            printw("%s: ", reg.name);
            if (p_val != val) {
                attron(A_STANDOUT);
            }
            printw("0x%016llx", val);
            if (p_val != val) {
                attroff(A_STANDOUT);
            }
        };

        for (size_t n = 0; n < size / regs_per_line; n++) {
            for (size_t m = 0; m < regs_per_line; m++) {
                const auto idx = regs_per_line * n + m;
                out_reg(regs[idx], vals[idx], p_vals ? (*p_vals)[idx] : vals[idx], m);
            }
            move_ry(1, 1);
        }

        if (const auto regs_rem = size % regs_per_line) {
            const auto regs_last = (size / regs_per_line) * regs_per_line;
            for (size_t m = 0; m < regs_rem; m++) {
                const auto idx = regs_last + m;
                out_reg(regs[idx], vals[idx], p_vals ? (*p_vals)[idx] : vals[idx], m);
            }
            move_ry(1, 1);
        }
    }

    inline void vm_cpu_dump_cpsr(uint64_t cpsr, uint64_t p_cpsr)
    {
        move_ry(1, 1);
        printw("PSTATE:");
        const auto vals = hv::cpsr_brvals(cpsr);
        const auto p_vals = hv::cpsr_brvals(p_cpsr);

        for (size_t n = 0; n < hv::cpsr_bregs.size(); n++) {
            const char* name{hv::cpsr_bregs[n].name};
            uint64_t val{vals[n]};

            if (n == 0) {
                // M3_0
                switch (static_cast<hv::cpsr_m3_0_elx_t>(vals[n])) {
                    case hv::cpsr_m3_0_el0:
                        name = "EL0";
                        break;
                    case hv::cpsr_m3_0_el1_sp0:
                        name = "EL1_SP0";
                        break;
                    case hv::cpsr_m3_0_el1_sp1:
                        name = "EL1_SP1";
                        break;
                    case hv::cpsr_m3_0_el2_sp0:
                        name = "EL2_SP0";
                        break;
                    case hv::cpsr_m3_0_el2_sp2:
                        name = "EL2_SP2";
                        break;
                }
            }
            printw(" ");
            if (p_vals[n] != val) {
                attron(A_STANDOUT);
            }
            printw("%s(%d)", name, val);
            if (p_vals[n] != val) {
                attroff(A_STANDOUT);
            }
        }
        move_ry(1, 1);
    }

    inline void vm_cpu_dump_regs(const vm::cpu_t::regs_t& regs, const vm::cpu_t::regs_t* p_regs)
    {
        dump_regs(hv::base_regs, regs.base, p_regs ? &p_regs->base : nullptr);
        const auto cpsr = regs.base[regs.base.size() - 1];
        const auto p_cpsr = p_regs ? p_regs->base[p_regs->base.size() - 1] : cpsr;
        vm_cpu_dump_cpsr(cpsr, p_cpsr);
        dump_regs(hv::sys_regs, regs.sys, p_regs ? &p_regs->sys : nullptr, 2);
    }

    void vm_cpu_instr(const vm::vm_t& vm, uint64_t pc, size_t hist_size = 3)
    {
        char instr[128];
        const auto decode = [&](auto pc, auto opcode)
        {
            (void)pc; // Ignore program counter
            memset(instr, 0, sizeof(instr));
            a64_inst_t result;
            if (a64_dasm_inst(opcode, &result) == 0 && result.valid) {
                strncpy(instr, result.full_inst, sizeof(instr) - 1);
                instr[sizeof(instr) - 1] = '\0';
            } else {
                strcpy(instr, "<unknown>");
            }
        };

        move_ry(1, 5);
        // previous instructions
        for (auto x = 0u; x < hist_size; x++) {
            const auto prev_pc = pc - ((hist_size - x) * 4);
            if (const auto opcode = vm.opcode(prev_pc)) {
                decode(prev_pc, *opcode);
                printw("  0x%016llx %08x %s", prev_pc, *opcode, instr);
            }
            move_ry(1, 5);
        }

        // current instruction
        attron(A_STANDOUT);
        printw("> 0x%016llx", pc);
        if (const auto opcode = vm.opcode(pc)) {
            decode(pc, *opcode);
            printw(" %08x %s", *opcode, instr);
        } else {
            printw(" ??? ");
        }
        attroff(A_STANDOUT);
        move_ry(1, 5);
        // next instructions
        for (auto x = 0u; x < hist_size; x++) {
            const auto next_pc = pc + ((x + 1) * 4);
            if (const auto opcode = vm.opcode(next_pc)) {
                decode(next_pc, *opcode);
                printw("  0x%016llx %08x %s", next_pc, *opcode, instr);
            }
            move_ry(1, 5);
        }

        move_ry(1, 1);
    }

    void vm_cpu_snap_render(const vm::vm_t& vm, const vm::cpu_t::snap_t &snap,
                            const vm::cpu_t::snap_t* p_snap, size_t focus_cpu, bool multi_cpu)
    {
        const auto& [cpu, ticks, state, regs, exits, exit] = snap;

        const double cpu_time = (double)ticks / hv::sys_info().tick_freq;
        if (cpu == focus_cpu) {
            attron(A_BOLD);
        }
        move_ry(-1, 20);
        std::visit([cpu = cpu, cpu_time, exit = exit, exits = exits](const auto& x) {
            printw(" CPU %d %s, CPU_TIME: %.6lfs, HV_EXITS: %llu", cpu, x.name, cpu_time, exits);
            if constexpr (std::is_same_v<decltype(x), const vm::cpu_t::failed_state_t&>) {
                printw(" - %s (press 'q' to quit)", x.reason);
            } else {
                if (exit) {
                    const auto vm_exit = hv::vcpu_exit(exit->reason);
                    printw("; HV_EXIT: %s (%d)", vm_exit.name, vm_exit.id);

                    if (exit->reason == HV_EXIT_REASON_EXCEPTION) {
                        const auto esyn_cls = hv::esyn_class(exit->exception.syndrome);
                        printw(", %s (%d), 0x%016x", esyn_cls.name, esyn_cls.value, exit->exception.syndrome);
                        if (exit->exception.virtual_address != 0 || exit->exception.physical_address != 0) {
                            move_ry(1, 20);
                            printw(" GVA: 0x%llx", exit->exception.virtual_address);
                            printw(", GPA: 0x%llx", exit->exception.physical_address);
                        }
                    }
                }
            }
        }, state);
        printw(" ");
        if (cpu == focus_cpu) {
            attroff(A_BOLD);
        }

        const decltype(regs)* p_regs = p_snap ? &p_snap->regs : nullptr;
        vm_cpu_dump_regs(regs, p_regs);

        vm_cpu_instr(vm, regs.base[regs.base.size() - 2], multi_cpu ? 1 : 5);
    }

    inline void render_hline()
    {
        hline(0, COLS); move_ry(1, 1);
    }

    using cpu_ptr_t = std::unique_ptr<vm::cpu_t>;
    using cpus_t = std::vector<cpu_ptr_t>;

    struct scoped_event_t
    {
        scoped_event_t(uint32_t id, uint64_t a1 = 0, uint64_t a2 = 0, uint64_t a3 = 0, uint64_t a4 = 0)
            : _a1{a1}, _a2{a2}, _a3{a3}, _a4{a4}, _id{id}
        {
            kdebug_trace(HV_APP_EVENT_CODE(_id) | DBG_FUNC_START, _a1, _a2, _a3, _a4);
        }
        ~scoped_event_t()
        {
            kdebug_trace(HV_APP_EVENT_CODE(_id) | DBG_FUNC_END, _a1, _a2, _a3, _a4);
        }

        scoped_event_t(const scoped_event_t&) = delete;
        scoped_event_t& operator =(const scoped_event_t&) = delete;
    private:
        uint64_t _a1, _a2, _a3, _a4;
        uint32_t _id;
    };

    //! help window
    void help_window()
    {
        constexpr auto help_lines = 15, help_cols = 50;
        auto w = subwin(stdscr, help_lines, help_cols, 5, 20);
        wclear(w);
        box(w, 0, 0);

        auto y_pos = 2;
        mvwaddstr(w, y_pos, 3, "VM CPU Control");
        y_pos += 2;

        mvwaddstr(w, y_pos++, 3, "  - 'h'   - help");
        mvwaddstr(w, y_pos++, 3, "  - 'q'   - quit");
        mvwaddstr(w, y_pos++, 3, "  - 'r/R' - run focus/all cpu(s)");
        mvwaddstr(w, y_pos++, 3, "  - 's/S' - step focus/all cpu(s)");
        mvwaddstr(w, y_pos++, 3, "  - 'p/P' - pause focus/all cpu(s)");
        mvwaddstr(w, y_pos++, 3, "  - 'TAB' - set focus cpu");
        mvwaddstr(w, y_pos++, 3, "  - 'x'   - exit focus cpu");

        y_pos++;
        mvwaddstr(w, y_pos++, 3, "Press a key to continue");
        wrefresh(w);

        // wait for a key
        while (getch() == ERR);

        delwin(w);
    };

    void run_loop(const vm::vm_t& vm, const cpus_t& cpus)
    {
        using snaps_t = std::vector<vm::cpu_t::snap_t>;
        using clock_t = std::chrono::high_resolution_clock;
        constexpr auto refresh_time = std::chrono::milliseconds{16};

        size_t focus_cpu = 0;
        auto snap_duration = clock_t::now() - clock_t::now();

        // previous snaps
        std::optional<snaps_t> p_snaps;
        snaps_t l_snaps; // last snaps

        for (;;) {
            scoped_event_t loop_ev{1};
            if (snap_duration < refresh_time) {
                std::this_thread::sleep_for(refresh_time - snap_duration);
            }
            const auto start_snap = clock_t::now();

            snaps_t snaps;
            std::for_each(begin(cpus), end(cpus), [&](const auto& cpu) { snaps.emplace_back(cpu->snap()); });
            if (p_snaps) {
                for (size_t n = 0; n < p_snaps->size(); n++) {
                    if (l_snaps[n].exits != snaps[n].exits) {
                        (*p_snaps)[n] = l_snaps[n];
                    }
                }
            } else {
                p_snaps = snaps;
            }
            l_snaps = snaps;

            clear();
            box(stdscr, 0, 0);
            for (size_t n = 0; n < snaps.size(); n++) {
                render_hline();
                vm_cpu_snap_render(vm, snaps[n], p_snaps ? &(*p_snaps)[n] : nullptr, focus_cpu, snaps.size() > 1);
            }

            refresh();
            snap_duration = clock_t::now() - start_snap;
            const auto& cpu = cpus[focus_cpu];

            const auto ch = getch();
            kdebug_trace(HV_APP_EVENT_CODE(2), ch, errno, 0, 0);

            if (ch == 27/* ESC */ || ch == 'q') {
                break;
            } else if (ch == 9/* TAB */) {
                focus_cpu = (focus_cpu + 1) % cpus.size();
            } else {
                switch (ch) {
                    // run
                    case 'r':
                        cpu->control(vm::cpu_cmd_t::run);
                        break;
                    case 'R':
                        std::for_each(begin(cpus), end(cpus), [](const auto& cpu) { cpu->control(vm::cpu_cmd_t::run); });
                        break;

                    case 'h':
                    case '?':
                        help_window();
                        break;

                    // step
                    case 10:
                    case 's':
                        cpu->control(vm::cpu_cmd_t::step);
                        break;
                    case 'S':
                        std::for_each(begin(cpus), end(cpus), [](const auto& cpu) { cpu->control(vm::cpu_cmd_t::step); });
                        break;

                    // pause
                    case ' ':
                    case 'p':
                        cpu->control(vm::cpu_cmd_t::pause);
                        break;
                    case 'P':
                        std::for_each(begin(cpus), end(cpus), [](const auto& cpu) { cpu->control(vm::cpu_cmd_t::pause); });
                        break;

                    // exit
                    case 'x':
                        cpu->exit();
                        break;
                    case 'X':
                        std::for_each(begin(cpus), end(cpus), [](const auto& cpu) { cpu->exit(); });
                        break;

                    default:
                        break;
                }
            }
        }
    }

    //! file load
    using blob_t = std::vector<uint8_t>;
    std::optional<blob_t> load_file(const std::string& path, size_t offset = 0)
    {
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        if (!file.is_open()) {
            std::cerr << "error: could not open file: " << path << std::endl;
            return std::nullopt;
        }

        // Get file size
        const auto file_size = file.tellg();

        if (file_size <= 0) {
            std::cerr << "error: file is empty: " << path << std::endl;
            return std::nullopt;
        }

        // Check if offset is valid
        if (offset >= static_cast<size_t>(file_size)) {
            std::cerr << "error: offset (" << offset << ") is beyond file size (" << file_size << ")" << std::endl;
            return std::nullopt;
        }

        // Seek to the specified offset
        file.seekg(offset, std::ios::beg);
        if (!file.good()) {
            std::cerr << "error: failed to seek to offset " << offset << " in file: " << path << std::endl;
            return std::nullopt;
        }

        // Calculate remaining size from offset
        const auto remaining_size = static_cast<size_t>(file_size) - offset;
        std::vector<uint8_t> file_buf(remaining_size);
        file.read(reinterpret_cast<char*>(file_buf.data()), remaining_size);

        if (!file.good()) {
            std::cerr << "error: failed to read file: " << path << std::endl;
            return std::nullopt;
        }

        // success
        return file_buf;
    }

    //! Print usage information
    void print_usage(const char* program_name)
    {
        std::cout << "Usage: " << program_name << " [OPTIONS]\n"
                  << "\n"
                  << "Options:\n"
                  << "  -c, --code FILE    Executable code binary file\n"
                  << "  -o, --offset NUM   Offset in bytes to start copying from the code file (default: 0)\n"
                  << "                     Supports decimal, hex (0x prefix), and octal (0 prefix) formats\n"
                  << "  -2, --dual-cpu     Enable second CPU in the virtual machine\n"
                  << "  -h, --help         Show this help message\n"
                  << std::endl;
    }
}

int main(int argc, char* argv[])
{
    std::string code_file;
    size_t offset = 0;
    bool dual_cpu = false;

    // Parse command line arguments
    static struct option long_options[] = {
        {"code", required_argument, 0, 'c'},
        {"offset", required_argument, 0, 'o'},
        {"dual-cpu", no_argument, 0, '2'},
        {"help", no_argument, 0, 'h'},
        {0, 0, 0, 0}
    };

    int opt;
    int option_index = 0;
    while ((opt = getopt_long(argc, argv, "c:o:2h", long_options, &option_index)) != -1) {
        switch (opt) {
            case 'c':
                code_file = optarg;
                break;
            case 'o':
                try {
                    offset = std::stoull(optarg, nullptr, 0); // Support decimal, hex (0x), octal (0)
                } catch (const std::exception& e) {
                    std::cerr << "error: invalid offset value: " << optarg << std::endl;
                    print_usage(argv[0]);
                    return 1;
                }
                break;
            case '2':
                dual_cpu = true;
                break;
            case 'h':
                print_usage(argv[0]);
                return 0;
            case '?':
                // getopt_long already printed an error message
                print_usage(argv[0]);
                return 1;
            default:
                print_usage(argv[0]);
                return 1;
        }
    }

    // check code file
    if (code_file.empty()) {
        print_usage(argv[0]);
        return 1;
    }

    vm::vm_t vm{false};
    vm.map_exec_memory(_64mb, 0); // executable code (max 64mb)

    vm.map_data_memory(_64mb, _64mb); // stack (1)

    // load code from file
    if (const auto data = load_file(code_file, offset)) {
        // copy code
        if (const auto& code_exec = vm.ipa_lookup(0)) {
            memcpy(code_exec->first.addr(), data->data(), std::min(data->size(), _64mb));
        }
    } else {
        return 1;
    }

    cpus_t cpus;
    cpus.emplace_back(std::make_unique<vm::cpu_t>(0, 0ull, _64mb * 2));
    if (dual_cpu) {
        vm.map_data_memory(_64mb, _64mb * 2); // stack (second cpu)
        cpus.emplace_back(std::make_unique<vm::cpu_t>(1, 0ull, _64mb * 3));
    }

    for (const auto& cpu : cpus) {
        cpu->init();
    }

    struct sigaction sa{};
    sa.sa_flags = 0; // we use SIGINT to interrupt getch, etc.
                     // so make sure we do not restart syscall
                     // here (SA_RESTART flag is off)
    sa.sa_handler = [](auto) { };
    sigaction(SIGINT, &sa, nullptr);

    initscr();
    raw();
    noecho();

    set_escdelay(0);
    keypad(stdscr, 1);
    curs_set(0);

    run_loop(vm, cpus);

    endwin();

    return 0;
}

#include "Blueprint.h"
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <thread>
#include <stdexcept>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <sys/resource.h>
#include <sys/wait.h>
#include <signal.h>
#include <unistd.h>
#endif

namespace tide {
namespace {
namespace fs = std::filesystem;
bool regular(const File& p) {
    std::error_code ec;
    return p.is_absolute() && fs::is_regular_file(p, ec) && !ec;
}
File executable(bool blender, const File& assets) {
    const char* setting = std::getenv(blender ? "UNIVERSE_BLENDER" : "UNIVERSE_FREECAD_PYTHON");
    if (!setting || !*setting)
        setting = std::getenv(blender ? "FARTIDE_BLENDER" : "FARTIDE_FREECAD_PYTHON");
    if (setting && regular(fs::u8path(setting)))
        return fs::u8path(setting);
    // Optional paths for an existing local toolchain. Never search next to a
    // dropped design, the working directory or an untrusted system PATH.
    std::ifstream local(assets / "data" / "tools.local");
    std::string s;
    for (int i = 0; i < 2 && std::getline(local, s); ++i) {
        if (!s.empty() && s.back() == '\r')
            s.pop_back();
        if (i == int(!blender) && regular(fs::u8path(s)))
            return fs::u8path(s);
    }
#ifdef _WIN32
    File dir = LR"(C:\Program Files)";
    if (blender)
        dir /= L"Blender Foundation";
    std::error_code ec;
    std::vector<File> options;
    for (auto& e : fs::directory_iterator(dir, ec)) {
        if (e.path().filename().u8string().find(blender ? "Blender " : "FreeCAD ") != 0)
            continue;
        auto p = e.path() / (blender ? "blender.exe" : "bin/python.exe");
        if (regular(p))
            options.push_back(p);
    }
    if (!options.empty())
        return *std::max_element(options.begin(), options.end());
#else
    File p = blender ? "/usr/bin/blender" : "/opt/freecad/bin/python";
    if (regular(p))
        return p;
#endif
    throw std::runtime_error(blender ? "需要本机 Blender   /   也可导出 STL"
                                     : "需要本机 FreeCAD Python   /   也可导出 STL");
}
#ifdef _WIN32
struct Handle {
    HANDLE v;
    ~Handle() {
        if (v)
            CloseHandle(v);
    }
};
#endif
} // namespace
void Importer::convert(const File& src, const File& assets, const File& to, bool blender) {
    auto tool = executable(blender, assets);
    auto script = fs::absolute(assets / "data" / "bridge.py");
    if (!regular(script))
        throw std::runtime_error("缺少本地转换脚本");
    std::vector<File> args{tool};
    if (blender)
        args.insert(args.end(), {"--background", "--factory-startup", "--disable-autoexec", "--threads", "2",
                                 "--python-exit-code", "31", "--python", script, "--"});
    else
        args.insert(args.end(), {"-I", script});
    args.push_back(fs::absolute(src));
    args.push_back(fs::absolute(to));
    auto until = std::chrono::steady_clock::now() + std::chrono::seconds(60);
    bool ok = false;
#ifdef _WIN32
    std::wstring command;
    for (auto& arg : args) {
        if (arg.native().find(L'"') != std::wstring::npos)
            throw std::runtime_error("路径无效");
        if (!command.empty())
            command += L' ';
        command += L"\"" + arg.wstring() + L"\"";
    }
    Handle job{CreateJobObjectW(nullptr, nullptr)};
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION caps{};
    caps.BasicLimitInformation.LimitFlags =
        JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_JOB_MEMORY | JOB_OBJECT_LIMIT_ACTIVE_PROCESS;
    caps.BasicLimitInformation.ActiveProcessLimit = 4;
    caps.JobMemoryLimit = SIZE_T(blender ? 2560 : 1536) * 1024 * 1024;
    if (!job.v || !SetInformationJobObject(job.v, JobObjectExtendedLimitInformation, &caps, sizeof(caps)))
        throw std::runtime_error("无法初始化内存限制");
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESHOWWINDOW;
    startup.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION p{};
    if (!CreateProcessW(tool.c_str(), command.data(), nullptr, nullptr, FALSE,
                        CREATE_SUSPENDED | CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, nullptr,
                        tool.parent_path().c_str(), &startup, &p))
        throw std::runtime_error("无法启动本机建模工具");
    Handle worker{p.hProcess}, thread{p.hThread};
    if (!AssignProcessToJobObject(job.v, p.hProcess) || ResumeThread(p.hThread) == DWORD(-1)) {
        TerminateProcess(p.hProcess, 1);
        WaitForSingleObject(p.hProcess, 1000);
        throw std::runtime_error("后台转换进程被拒绝");
    }
    while (!stop && std::chrono::steady_clock::now() < until) {
        if (WaitForSingleObject(p.hProcess, 40) == WAIT_OBJECT_0) {
            DWORD code = 1;
            ok = GetExitCodeProcess(p.hProcess, &code) && code == 0;
            break;
        }
    }
    if (!ok) {
        TerminateJobObject(job.v, 1);
        WaitForSingleObject(p.hProcess, 1500);
    }
#else
    std::vector<char*> argv;
    for (auto& a : args)
        argv.push_back(const_cast<char*>(a.c_str()));
    argv.push_back(nullptr);
    auto bin = tool.c_str();
    auto params = argv.data();
    pid_t pid = fork();
    if (pid < 0)
        throw std::runtime_error("无法启动建模工具");
    if (!pid) {
        setpgid(0, 0);
        rlimit cpu{60, 61}, memory{rlim_t(6144) * 1024 * 1024, rlim_t(6144) * 1024 * 1024};
        if (setrlimit(RLIMIT_CPU, &cpu) || setrlimit(RLIMIT_AS, &memory))
            _exit(2);
        execv(bin, params);
        _exit(1);
    }
    bool exited = false;
    while (!stop && std::chrono::steady_clock::now() < until) {
        int status = 0;
        if (waitpid(pid, &status, WNOHANG) == pid) {
            ok = WIFEXITED(status) && !WEXITSTATUS(status);
            exited = true;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(40));
    }
    if (!exited) {
        kill(-pid, SIGKILL);
        kill(pid, SIGKILL);
        waitpid(pid, nullptr, 0);
    }
#endif
    if (!ok) {
        if (stop)
            throw std::runtime_error("已取消导入");
        if (std::chrono::steady_clock::now() >= until)
            throw std::runtime_error("转换超时   /   请先简化模型");
        throw std::runtime_error(blender ? "转换失败   /   应用修改器，保留本地实体网格"
                                         : "STEP 转换失败   /   请检查闭合实体");
    }
}
bool Importer::start(File src, File assets) {
    if (busy())
        return false;
    stop = false;
    stage = 1;
    try {
        task = std::async(std::launch::async, [this, path = std::move(src), base = std::move(assets)] {
#ifdef _WIN32
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#endif
            return read(path, base);
        });
        return true;
    } catch (...) {
        stage = 0;
        return false;
    }
}
bool Importer::poll(Conversion& result) {
    if (!busy() || task.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        return false;
    try {
        result = task.get();
    } catch (...) {
        result.error = "导入失败";
    }
    if (stop) {
        result.design = {};
        result.error = "已取消导入";
    }
    stage = 0;
    return true;
}
} // namespace tide

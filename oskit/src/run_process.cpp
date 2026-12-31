#include "run_process.h"

#include <algorithm>
#include <iterator>
#include <stdexcept>
#include <thread>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <cstdlib>
#include <sstream>
#endif

namespace mirage::os {
namespace {

constexpr size_t kMaxOutput = 65536;

[[noreturn]] void cannotStart(const std::filesystem::path& exe) {
  const auto s = exe.u8string();
  throw std::runtime_error(std::string(s.begin(), s.end()) + " could not be started");
}

void append(std::string& out, const char* data, size_t n) {
  out.append(data, std::min(n, kMaxOutput - out.size()));
}

#ifdef _WIN32

struct Handle {
  HANDLE h = nullptr;
  Handle() = default;
  explicit Handle(HANDLE x) : h(x) {}
  ~Handle() { close(); }
  Handle(const Handle&) = delete;
  Handle& operator=(const Handle&) = delete;
  void close() {
    if (h) CloseHandle(h);
    h = nullptr;
  }
};

// One argument quoted the way CommandLineToArgvW and the C runtime undo it.
std::wstring quoted(const std::wstring& arg) {
  std::wstring out = L"\"";
  size_t slashes = 0;
  for (const wchar_t c : arg) {
    if (c == L'"') out.append(slashes + 1, L'\\');
    slashes = c == L'\\' ? slashes + 1 : 0;
    out += c;
  }
  return out.append(slashes, L'\\') + L'"';
}

#endif

}  // namespace

#ifdef _WIN32

ProcessResult runProcess(const std::filesystem::path& exe, const std::vector<std::string>& args,
                         const std::filesystem::path& cwd, std::chrono::milliseconds limit) {
  const std::filesystem::path program = std::filesystem::absolute(exe);
  std::wstring command = quoted(program.wstring());
  for (const auto& a : args)
    command += L" " + quoted(std::filesystem::path(std::u8string(a.begin(), a.end())).wstring());

  SECURITY_ATTRIBUTES inherit{sizeof inherit, nullptr, TRUE};
  Handle readEnd, writeEnd;
  if (!CreatePipe(&readEnd.h, &writeEnd.h, &inherit, 0) ||
      !SetHandleInformation(readEnd.h, HANDLE_FLAG_INHERIT, 0))
    throw std::runtime_error("no pipe for the assembler's output");

  // Everything the program starts dies with the job.
  Handle job(CreateJobObjectW(nullptr, nullptr));
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
  info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
  if (!job.h ||
      !SetInformationJobObject(job.h, JobObjectExtendedLimitInformation, &info, sizeof info))
    throw std::runtime_error("no job object for the assembler");

  STARTUPINFOW si{};
  si.cb = sizeof si;
  si.dwFlags = STARTF_USESTDHANDLES;
  si.hStdOutput = si.hStdError = writeEnd.h;
  PROCESS_INFORMATION pi{};
  if (!CreateProcessW(program.c_str(), command.data(), nullptr, nullptr, TRUE,
                      CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, cwd.c_str(), &si, &pi))
    cannotStart(exe);
  Handle process(pi.hProcess), thread(pi.hThread);
  writeEnd.close();
  if (!AssignProcessToJobObject(job.h, process.h)) {
    TerminateProcess(process.h, 1);
    cannotStart(exe);
  }

  ProcessResult result;
  std::thread reader([&] {
    char buffer[4096];
    DWORD n = 0;
    while (ReadFile(readEnd.h, buffer, sizeof buffer, &n, nullptr) && n)
      append(result.output, buffer, n);
  });
  ResumeThread(thread.h);
  result.timedOut = WaitForSingleObject(process.h, DWORD(limit.count())) != WAIT_OBJECT_0;
  // Also ends children left behind by a normal exit; they would hold the pipe open.
  TerminateJobObject(job.h, 1);
  WaitForSingleObject(process.h, INFINITE);
  reader.join();
  DWORD code = 1;
  GetExitCodeProcess(process.h, &code);
  result.exitCode = int(code);
  return result;
}

std::filesystem::path findProgram(const std::string& name) {
  const std::filesystem::path file = name + ".exe";
  wchar_t own[32768];  // the longest path Windows allows
  const DWORD n = GetModuleFileNameW(nullptr, own, DWORD(std::size(own)));
  if (n > 0 && n < std::size(own)) {
    const auto beside = std::filesystem::path(own).parent_path() / file;
    if (std::filesystem::exists(beside)) return beside;
  }
  // Not SearchPathW's default order, which includes the current folder.
  const DWORD size = GetEnvironmentVariableW(L"PATH", nullptr, 0);
  if (size == 0) return {};
  std::wstring dirs(size, L'\0');
  dirs.resize(GetEnvironmentVariableW(L"PATH", dirs.data(), size));
  const DWORD found =
      SearchPathW(dirs.c_str(), file.c_str(), nullptr, DWORD(std::size(own)), own, nullptr);
  return found > 0 && found < std::size(own) ? std::filesystem::path(own) : std::filesystem::path();
}

#else

ProcessResult runProcess(const std::filesystem::path& exe, const std::vector<std::string>& args,
                         const std::filesystem::path& cwd, std::chrono::milliseconds limit) {
  using Clock = std::chrono::steady_clock;
  const std::string program = std::filesystem::absolute(exe).string();
  if (access(program.c_str(), X_OK) != 0) cannotStart(exe);
  std::vector<char*> argv{const_cast<char*>(program.c_str())};
  for (const auto& a : args) argv.push_back(const_cast<char*>(a.c_str()));
  argv.push_back(nullptr);

  int fds[2];
  if (pipe(fds) != 0) throw std::runtime_error("no pipe for the assembler's output");
  const pid_t pid = fork();
  if (pid < 0) {
    close(fds[0]);
    close(fds[1]);
    cannotStart(exe);
  }
  if (pid == 0) {
    setpgid(0, 0);
    dup2(fds[1], STDOUT_FILENO);
    dup2(fds[1], STDERR_FILENO);
    close(fds[0]);
    close(fds[1]);
    if (chdir(cwd.c_str()) == 0) execv(program.c_str(), argv.data());
    _exit(127);
  }
  setpgid(pid, pid);  // in both, so the group exists whichever runs first
  close(fds[1]);
  fcntl(fds[0], F_SETFL, O_NONBLOCK);

  ProcessResult result;
  const auto deadline = Clock::now() + limit;
  int status = 0;
  const auto drain = [&] {
    char buffer[4096];
    ssize_t n;
    while ((n = read(fds[0], buffer, sizeof buffer)) > 0) append(result.output, buffer, size_t(n));
  };
  for (;;) {
    drain();
    const pid_t done = waitpid(pid, &status, WNOHANG);
    if (done == pid) break;
    if (Clock::now() >= deadline) {
      result.timedOut = true;
      kill(-pid, SIGKILL);
      while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
      }
      break;
    }
    pollfd p{fds[0], POLLIN, 0};
    // A closed pipe returns at once; the pause keeps that from spinning.
    if (poll(&p, 1, 10) > 0 && !(p.revents & POLLIN)) usleep(5000);
  }
  if (!result.timedOut) kill(-pid, SIGKILL);  // children left behind
  drain();
  close(fds[0]);
  result.exitCode = WIFEXITED(status) ? WEXITSTATUS(status) : 1;
  return result;
}

std::filesystem::path findProgram(const std::string& name) {
  std::error_code ec;
  const auto own = std::filesystem::read_symlink("/proc/self/exe", ec);
  std::string dirs = ec ? std::string() : own.parent_path().string();
  if (const char* path = std::getenv("PATH")) dirs += std::string(":") + path;
  std::istringstream list(dirs);
  for (std::string dir; std::getline(list, dir, ':');) {
    if (dir.empty()) continue;
    const auto file = std::filesystem::path(dir) / name;
    if (std::filesystem::is_regular_file(file, ec) && access(file.c_str(), X_OK) == 0) return file;
  }
  return {};
}

#endif

}  // namespace mirage::os

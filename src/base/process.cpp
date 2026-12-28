#include "process.h"

#include "dbg.h"
#include "str.h"
#include "windows.h"

#if defined(CONF_FAMILY_UNIX)
#include <sys/wait.h> // waitpid
#include <unistd.h> // _exit, fork, getpid

#include <csignal> // kill
#include <cstdlib> // malloc, free
#elif defined(CONF_FAMILY_WINDOWS)
#include "mem.h"

#include <objbase.h> // required for shellapi.h
#include <process.h> // _getpid
#include <shellapi.h> // ShellExecuteExW
#include <windows.h> // CloseHandle, GetExitCodeProcess, TerminateProcess

#include <cfenv> // fesetenv
#include <cstring> // std::wstring
#include <vector>
#else
#error NOT IMPLEMENTED
#endif

int process_id()
{
#if defined(CONF_FAMILY_WINDOWS)
	return _getpid();
#else
	return getpid();
#endif
}

#if !defined(CONF_PLATFORM_ANDROID)
PROCESS process_execute(const char *file, EShellExecuteWindowState window_state, const char **arguments, const size_t num_arguments)
{
	dbg_assert((arguments == nullptr) == (num_arguments == 0), "Invalid number of arguments");
	dbg_assert(num_arguments < 1024, "Too many arguments: %d", (int)num_arguments);
#if defined(CONF_FAMILY_WINDOWS)
	dbg_assert(str_endswith_nocase(file, ".bat") == nullptr && str_endswith_nocase(file, ".cmd") == nullptr, "Running batch files not allowed");
	dbg_assert(str_endswith(file, ".exe") != nullptr || num_arguments == 0, "Arguments only allowed with .exe files");

	const std::wstring wide_file = windows_utf8_to_wide(file);
	std::wstring wide_arguments = windows_args_to_wide(arguments, num_arguments);

	SHELLEXECUTEINFOW info;
	mem_zero(&info, sizeof(SHELLEXECUTEINFOW));
	info.cbSize = sizeof(SHELLEXECUTEINFOW);
	info.lpVerb = L"open";
	info.lpFile = wide_file.c_str();
	info.lpParameters = num_arguments > 0 ? wide_arguments.c_str() : nullptr;
	switch(window_state)
	{
	case EShellExecuteWindowState::FOREGROUND:
		info.nShow = SW_SHOW;
		break;
	case EShellExecuteWindowState::BACKGROUND:
		info.nShow = SW_SHOWMINNOACTIVE;
		break;
	default:
		dbg_assert_failed("Invalid window_state: %d", static_cast<int>(window_state));
	}
	info.fMask = SEE_MASK_NOCLOSEPROCESS;
	// Save and restore the FPU control word because ShellExecute might change it
	fenv_t floating_point_environment;
	int fegetenv_result = fegetenv(&floating_point_environment);
	ShellExecuteExW(&info);
	if(fegetenv_result == 0)
		fesetenv(&floating_point_environment);
	return info.hProcess;
#elif defined(CONF_FAMILY_UNIX)
	char **argv = (char **)malloc((num_arguments + 2) * sizeof(*argv));
	pid_t pid;
	argv[0] = (char *)file;
	for(size_t i = 0; i < num_arguments; ++i)
	{
		argv[i + 1] = (char *)arguments[i];
	}
	argv[num_arguments + 1] = nullptr;
	pid = fork();
	if(pid == -1)
	{
		free(argv);
		return 0;
	}
	if(pid == 0)
	{
		execvp(file, argv);
		_exit(1);
	}
	free(argv);
	return pid;
#endif
}

bool process_restart_executable(const char *file)
{
	if(!file || file[0] == '\0')
		return false;
#if defined(CONF_FAMILY_WINDOWS)
	std::wstring wide_file = windows_utf8_to_wide(file);
	for(wchar_t &ch : wide_file)
	{
		if(ch == L'/')
			ch = L'\\';
	}

	std::wstring wide_dir;
	const size_t last_sep = wide_file.find_last_of(L'\\');
	if(last_sep != std::wstring::npos && last_sep > 0)
	{
		wide_dir = wide_file.substr(0, last_sep);
		if(wide_dir.size() == 2 && wide_dir[1] == L':')
			wide_dir.push_back(L'\\');
	}

	std::wstring cmd_line = L"\"" + wide_file + L"\"";
	std::vector<wchar_t> cmd_buf(cmd_line.begin(), cmd_line.end());
	cmd_buf.push_back(L'\0');

	STARTUPINFOW si;
	mem_zero(&si, sizeof(si));
	si.cb = sizeof(si);
	si.dwFlags = STARTF_USESHOWWINDOW;
	si.wShowWindow = SW_SHOWNORMAL;

	// Retry briefly in case Windows Defender / AV is scanning the freshly replaced .exe
	for(int attempt = 0; attempt < 12; ++attempt)
	{
		PROCESS_INFORMATION pi;
		mem_zero(&pi, sizeof(pi));
		if(CreateProcessW(
			   wide_file.c_str(),
			   cmd_buf.data(),
			   nullptr,
			   nullptr,
			   FALSE,
			   0,
			   nullptr,
			   wide_dir.empty() ? nullptr : wide_dir.c_str(),
			   &si,
			   &pi))
		{
			CloseHandle(pi.hThread);
			CloseHandle(pi.hProcess);
			return true;
		}

		const DWORD err = GetLastError();
		const bool transient = (err == ERROR_SHARING_VIOLATION || err == ERROR_LOCK_VIOLATION || err == ERROR_ACCESS_DENIED || err == ERROR_FILE_NOT_FOUND);
		if(!transient)
			break;
		Sleep(250);
	}

	// Fallback to ShellExecuteExW (e.g. if elevation is required) with explicit working directory
	SHELLEXECUTEINFOW info;
	mem_zero(&info, sizeof(info));
	info.cbSize = sizeof(info);
	info.lpVerb = L"open";
	info.lpFile = wide_file.c_str();
	info.lpDirectory = wide_dir.empty() ? nullptr : wide_dir.c_str();
	info.nShow = SW_SHOWNORMAL;
	info.fMask = SEE_MASK_NOCLOSEPROCESS;
	fenv_t floating_point_environment;
	int fegetenv_result = fegetenv(&floating_point_environment);
	const BOOL ok = ShellExecuteExW(&info);
	if(fegetenv_result == 0)
		fesetenv(&floating_point_environment);
	if(ok)
	{
		if(info.hProcess != nullptr)
			CloseHandle(info.hProcess);
		return true;
	}
	return false;
#else
	return process_execute(file, EShellExecuteWindowState::FOREGROUND) != INVALID_PROCESS;
#endif
}

int process_kill(PROCESS process)
{
#if defined(CONF_FAMILY_WINDOWS)
	BOOL success = TerminateProcess(process, 0);
	BOOL is_alive = process_is_alive(process);
	if(success || !is_alive)
	{
		CloseHandle(process);
		return true;
	}
	return false;
#elif defined(CONF_FAMILY_UNIX)
	if(!process_is_alive(process))
		return true;
	int status;
	kill(process, SIGTERM);
	return waitpid(process, &status, 0) != -1;
#endif
}

bool process_is_alive(PROCESS process)
{
	if(process == INVALID_PROCESS)
		return false;
#if defined(CONF_FAMILY_WINDOWS)
	DWORD exit_code;
	GetExitCodeProcess(process, &exit_code);
	return exit_code == STILL_ACTIVE;
#else
	return waitpid(process, nullptr, WNOHANG) == 0;
#endif
}

#endif // !defined(CONF_PLATFORM_ANDROID)

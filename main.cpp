#include <cerrno>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include <sys/stat.h>

#include "include/auth.h"
#include "include/version.h"
#include "src/ProgressBar.h"

#ifdef _WIN32
#include <io.h>
#include <windows.h>
#else
#include <termios.h>
#include <unistd.h>
#endif

namespace
{

const char *kUsage =
    "Usage: 2fa [option]...\n"
    "\n"
    "  -all            print every saved name with its current code\n"
    "  -a <name> [-c]  add a key (the Base32 secret is read from stdin)\n"
    "  -l              list saved names\n"
    "  -n <name> [-c]  print the code for <name>\n"
    "  -c              also copy the code to the system clipboard\n"
    "  -p              force the 30-second countdown (default: only on a terminal)\n"
    "  -q              never show the countdown\n"
    "  -h, --help      show this help\n"
    "  -v, --version   show the version\n"
    "\n"
    "Without arguments 2fa asks for a key and prints its code.\n";

struct Credential
{
    std::string name;
    std::string secret;
};

struct Options
{
    bool all = false;
    bool add = false;
    bool list = false;
    bool find = false;
    bool copy = false;
    bool forceCountdown = false;
    bool quiet = false;
    bool help = false;
    bool version = false;
    std::string name;
};

void printUsage(std::ostream &os, const std::string &keyFile)
{
    os << "2fa " TFA_VERSION "\n\n" << kUsage;
    os << "\nKey file: " << keyFile << " (override with TWOFA_KEY_FILE)\n";
}

std::string trim(const std::string &value)
{
    const char *whitespace = " \t\r\n";
    const size_t first = value.find_first_not_of(whitespace);
    if (first == std::string::npos)
    {
        return "";
    }
    const size_t last = value.find_last_not_of(whitespace);
    return value.substr(first, last - first + 1);
}

std::string toLower(const std::string &value)
{
    std::string lowered = value;
    for (char &c : lowered)
    {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return lowered;
}

bool stdinIsTty()
{
#ifdef _WIN32
    return _isatty(_fileno(stdin)) != 0;
#else
    return isatty(STDIN_FILENO) != 0;
#endif
}

bool stdoutIsTty()
{
#ifdef _WIN32
    return _isatty(_fileno(stdout)) != 0;
#else
    return isatty(STDOUT_FILENO) != 0;
#endif
}

/** Disables terminal echo while the object is alive. */
class EchoGuard
{
public:
    explicit EchoGuard(bool hide) : m_active(false)
    {
        if (!hide)
        {
            return;
        }
#ifdef _WIN32
        m_handle = GetStdHandle(STD_INPUT_HANDLE);
        if (m_handle != INVALID_HANDLE_VALUE && GetConsoleMode(m_handle, &m_mode))
        {
            const DWORD newMode = m_mode & ~static_cast<DWORD>(ENABLE_ECHO_INPUT);
            m_active = SetConsoleMode(m_handle, newMode) != 0;
        }
#else
        if (tcgetattr(STDIN_FILENO, &m_old) == 0)
        {
            struct termios noEcho = m_old;
            noEcho.c_lflag &= ~static_cast<tcflag_t>(ECHO);
            m_active = tcsetattr(STDIN_FILENO, TCSAFLUSH, &noEcho) == 0;
        }
#endif
    }

    ~EchoGuard()
    {
        if (!m_active)
        {
            return;
        }
#ifdef _WIN32
        SetConsoleMode(m_handle, m_mode);
#else
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &m_old);
#endif
    }

    EchoGuard(const EchoGuard &) = delete;
    EchoGuard &operator=(const EchoGuard &) = delete;

private:
    bool m_active;
#ifdef _WIN32
    HANDLE m_handle = INVALID_HANDLE_VALUE;
    DWORD m_mode = 0;
#else
    struct termios m_old = {};
#endif
};

bool readLine(const std::string &prompt, std::string &value, bool hideInput)
{
    std::cout << prompt << std::flush;

    EchoGuard guard(hideInput);
    if (!std::getline(std::cin, value))
    {
        if (hideInput)
        {
            std::cout << '\n';
        }
        return false;
    }

    if (hideInput)
    {
        std::cout << '\n';
    }
    return true;
}

std::string defaultKeyFile()
{
    const char *overridePath = std::getenv("TWOFA_KEY_FILE");
    if (overridePath != nullptr && *overridePath != '\0')
    {
        return overridePath;
    }

#ifdef _WIN32
    const char *profile = std::getenv("USERPROFILE");
    if (profile != nullptr && *profile != '\0')
    {
        return std::string(profile) + "\\2fakey.key";
    }
    return "2fakey.key";
#elif defined(__APPLE__)
    return "/private/etc/2fa/2fakey.key";
#else
    const char *home = std::getenv("HOME");
    if (home != nullptr && *home != '\0')
    {
        return std::string(home) + "/.config/2fa/2fakey.key";
    }
    return "/etc/2fa/2fakey.key";
#endif
}

bool fileExists(const std::string &file)
{
#ifdef _WIN32
    return GetFileAttributesA(file.c_str()) != INVALID_FILE_ATTRIBUTES;
#else
    struct stat st = {};
    return stat(file.c_str(), &st) == 0;
#endif
}

#ifdef _WIN32
bool makeDirs(const std::string &dir)
{
    const DWORD attributes = GetFileAttributesA(dir.c_str());
    if (attributes != INVALID_FILE_ATTRIBUTES)
    {
        return (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    }

    const size_t slash = dir.find_last_of("\\/");
    if (slash != std::string::npos && slash != 0)
    {
        if (!makeDirs(dir.substr(0, slash)))
        {
            return false;
        }
    }
    return CreateDirectoryA(dir.c_str(), nullptr) != 0 ||
           GetLastError() == ERROR_ALREADY_EXISTS;
}
#else
bool makeDirs(const std::string &dir)
{
    struct stat st = {};
    if (stat(dir.c_str(), &st) == 0)
    {
        return S_ISDIR(st.st_mode);
    }

    const size_t slash = dir.find_last_of('/');
    if (slash != std::string::npos && slash != 0)
    {
        if (!makeDirs(dir.substr(0, slash)))
        {
            return false;
        }
    }
    return mkdir(dir.c_str(), 0700) == 0 || errno == EEXIST;
}
#endif

bool ensureParentDirectory(const std::string &file)
{
    const size_t slash = file.find_last_of("/\\");
    if (slash == std::string::npos || slash == 0)
    {
        return true;
    }
    return makeDirs(file.substr(0, slash));
}

void restrictPermissions(const std::string &file)
{
#ifdef _WIN32
    (void)file;
#else
    if (chmod(file.c_str(), 0600) != 0)
    {
        std::cerr << "warning: could not restrict permissions of " << file << ": "
                  << std::strerror(errno) << '\n';
    }
#endif
}

bool loadCredentials(const std::string &file, std::vector<Credential> &credentials)
{
    credentials.clear();

    std::ifstream input(file);
    if (!input.is_open())
    {
        if (!fileExists(file))
        {
            return true; // nothing saved yet
        }
        std::cerr << "error: cannot open key file: " << file << '\n';
        return false;
    }

    std::string line;
    std::string pendingName;

    while (std::getline(input, line))
    {
        if (!line.empty() && line.back() == '\r')
        {
            line.pop_back();
        }

        if (line.rfind("name:", 0) == 0)
        {
            pendingName = line.substr(5);
        }
        else if (line.rfind("secret:", 0) == 0)
        {
            const std::string secret = line.substr(7);
            if (pendingName.empty() || auth::normalizeSecret(secret).empty())
            {
                std::cerr << "warning: skipping malformed entry in " << file << '\n';
                pendingName.clear();
                continue;
            }
            credentials.push_back({pendingName, secret});
            pendingName.clear();
        }
    }

    return true;
}

const Credential *findCredential(const std::vector<Credential> &credentials,
                                 const std::string &name)
{
    for (const Credential &credential : credentials)
    {
        if (credential.name == name)
        {
            return &credential;
        }
    }
    return nullptr;
}

bool normalizeAndValidate(const std::string &input, std::string &normalized)
{
    normalized = auth::normalizeSecret(input);
    if (normalized.empty())
    {
        std::cerr << "error: the key must not be empty\n";
        return false;
    }

    try
    {
        (void)auth::generateRawToken(normalized);
    }
    catch (const std::invalid_argument &e)
    {
        std::cerr << "error: invalid Base32 key: " << e.what() << '\n';
        return false;
    }

    return true;
}

bool saveCredential(const std::string &file, const std::string &name,
                    const std::string &secret)
{
    if (!ensureParentDirectory(file))
    {
        std::cerr << "error: cannot create the directory for " << file << '\n';
        return false;
    }

    std::ofstream output(file, std::ios::app);
    if (!output.is_open())
    {
        std::cerr << "error: cannot open key file for writing: " << file << '\n';
        return false;
    }

    output << "name:" << name << '\n';
    output << "secret:" << secret << '\n';

    const bool ok = static_cast<bool>(output);
    output.close();

    if (!ok)
    {
        std::cerr << "error: failed to write to " << file << '\n';
        return false;
    }

    restrictPermissions(file);
    return true;
}

bool addCredential(const std::string &file, const std::string &name,
                   const std::string &inputSecret, std::string &storedSecret)
{
    if (!normalizeAndValidate(inputSecret, storedSecret))
    {
        return false;
    }

    std::vector<Credential> credentials;
    if (!loadCredentials(file, credentials))
    {
        return false;
    }
    if (findCredential(credentials, name) != nullptr)
    {
        std::cerr << "error: '" << name << "' already exists in " << file
                  << " (delete the entry by hand to replace it)\n";
        return false;
    }

    return saveCredential(file, name, storedSecret);
}

bool computeToken(const std::string &secret, std::string &token, std::string &error)
{
    try
    {
        token = auth::generateToken(secret);
        return true;
    }
    catch (const std::invalid_argument &e)
    {
        error = e.what();
        token.clear();
        return false;
    }
}

bool runPipe(const char *command, const std::string &content)
{
    FILE *pipe = popen(command, "w");
    if (pipe == nullptr)
    {
        return false;
    }

    const bool written = std::fwrite(content.data(), 1, content.size(), pipe) == content.size();
    const int status = pclose(pipe);
    return written && status == 0;
}

bool copyToClipboard(const std::string &content)
{
#ifdef _WIN32
    if (OpenClipboard(nullptr) == 0)
    {
        return false;
    }
    EmptyClipboard();

    const HGLOBAL buffer = GlobalAlloc(GMEM_MOVEABLE, content.size() + 1);
    if (buffer == nullptr)
    {
        CloseClipboard();
        return false;
    }

    void *destination = GlobalLock(buffer);
    if (destination == nullptr)
    {
        GlobalUnlock(buffer);
        GlobalFree(buffer);
        CloseClipboard();
        return false;
    }

    std::memcpy(destination, content.c_str(), content.size() + 1);
    GlobalUnlock(buffer);

    const bool ok = SetClipboardData(CF_TEXT, buffer) != nullptr;
    CloseClipboard();
    if (!ok)
    {
        GlobalFree(buffer);
    }
    return ok;
#elif defined(__APPLE__)
    return runPipe("pbcopy", content);
#else
    return runPipe("wl-copy 2>/dev/null", content) ||
           runPipe("xclip -selection clipboard 2>/dev/null", content) ||
           runPipe("xsel --clipboard --input 2>/dev/null", content);
#endif
}

bool copyOrWarn(const std::string &token)
{
    if (copyToClipboard(token))
    {
        std::cout << "copied to clipboard.\n";
        return true;
    }
    std::cerr << "warning: could not copy to the clipboard (no supported clipboard tool found)\n";
    return false;
}

bool countdownWanted(const Options &options)
{
    if (options.quiet)
    {
        return false;
    }
    return options.forceCountdown || stdoutIsTty();
}

int interactiveMode(const std::string &keyFile)
{
    std::string input;
    if (!readLine("Please enter your token: ", input, stdinIsTty()))
    {
        std::cerr << "error: no key provided\n";
        return 1;
    }

    std::string secret;
    if (!normalizeAndValidate(input, secret))
    {
        return 1;
    }

    std::string token;
    std::string error;
    if (!computeToken(secret, token, error))
    {
        std::cerr << "error: invalid Base32 key: " << error << '\n';
        return 1;
    }

    std::string answer;
    if (!readLine("Whether to save(yes/no)? ", answer, false))
    {
        std::cerr << "error: no answer provided\n";
        return 1;
    }

    const std::string wanted = toLower(trim(answer));
    if (wanted == "yes" || wanted == "y")
    {
        std::vector<Credential> credentials;
        if (!loadCredentials(keyFile, credentials))
        {
            return 1;
        }

        bool saved = false;
        for (int attempt = 0; attempt < 3 && !saved; ++attempt)
        {
            std::string name;
            if (!readLine("the name you wish to save: ", name, false))
            {
                std::cerr << "error: no name provided\n";
                return 1;
            }

            name = trim(name);
            if (name.empty() || name.find(':') != std::string::npos)
            {
                std::cerr << "error: invalid name, please try again\n";
                continue;
            }
            if (findCredential(credentials, name) != nullptr)
            {
                std::cerr << "error: '" << name << "' already exists, please try again\n";
                continue;
            }
            if (!saveCredential(keyFile, name, secret))
            {
                return 1;
            }
            std::cout << "Saved '" << name << "' to " << keyFile << ".\n";
            saved = true;
        }

        if (!saved)
        {
            return 1;
        }
    }

    std::cout << "your dynamic token:" << token << std::endl;
    return 0;
}

} // namespace

int main(int argc, char *argv[])
{
    const std::string keyFile = defaultKeyFile();
    Options options;

    for (int i = 1; i < argc; ++i)
    {
        const std::string argument = argv[i];

        if (argument == "-h" || argument == "--help")
        {
            options.help = true;
        }
        else if (argument == "-v" || argument == "--version")
        {
            options.version = true;
        }
        else if (argument == "-all")
        {
            options.all = true;
        }
        else if (argument == "-c")
        {
            options.copy = true;
        }
        else if (argument == "-l")
        {
            options.list = true;
        }
        else if (argument == "-p")
        {
            options.forceCountdown = true;
        }
        else if (argument == "-q")
        {
            options.quiet = true;
        }
        else if (argument == "-a" || argument == "-n")
        {
            if (i + 1 >= argc)
            {
                std::cerr << "error: option " << argument << " requires a value\n";
                printUsage(std::cerr, keyFile);
                return 2;
            }

            const std::string name = argv[++i];
            if (name.empty() || name[0] == '-' || name.find(':') != std::string::npos ||
                name.find('\n') != std::string::npos)
            {
                std::cerr << "error: invalid name for " << argument << ": " << name << '\n';
                return 2;
            }

            if (argument == "-a")
            {
                options.add = true;
            }
            else
            {
                options.find = true;
            }
            options.name = name;
        }
        else
        {
            std::cerr << "error: unknown option: " << argument << '\n';
            printUsage(std::cerr, keyFile);
            return 2;
        }
    }

    if (options.version)
    {
        std::cout << "2fa " TFA_VERSION << '\n';
        return 0;
    }

    if (options.help)
    {
        printUsage(std::cout, keyFile);
        return 0;
    }

    if (argc == 1)
    {
        return interactiveMode(keyFile);
    }

    if (options.copy && !(options.add || options.find))
    {
        std::cerr << "error: -c can only be used together with -a or -n\n";
        return 2;
    }
    if (options.forceCountdown && options.quiet)
    {
        std::cerr << "error: -p and -q are mutually exclusive\n";
        return 2;
    }

    const int operations = (options.all ? 1 : 0) + (options.add ? 1 : 0) +
                           (options.list ? 1 : 0) + (options.find ? 1 : 0);
    if (operations == 0)
    {
        std::cerr << "error: no operation given\n";
        printUsage(std::cerr, keyFile);
        return 2;
    }
    if (operations > 1)
    {
        std::cerr << "error: choose only one of -all, -a, -l and -n\n";
        return 2;
    }

    if (options.all)
    {
        std::vector<Credential> credentials;
        if (!loadCredentials(keyFile, credentials))
        {
            return 1;
        }
        if (credentials.empty())
        {
            std::cout << "No saved keys in " << keyFile << ".\n";
            return 0;
        }

        bool failed = false;
        for (const Credential &credential : credentials)
        {
            std::string token;
            std::string error;
            if (computeToken(credential.secret, token, error))
            {
                std::cout << "Name: " << credential.name << ", Token: " << token << '\n';
            }
            else
            {
                std::cout << "Name: " << credential.name << ", Token: <invalid key: " << error
                          << ">\n";
                failed = true;
            }
        }
        return failed ? 1 : 0;
    }

    if (options.list)
    {
        std::vector<Credential> credentials;
        if (!loadCredentials(keyFile, credentials))
        {
            return 1;
        }
        if (credentials.empty())
        {
            std::cout << "No saved keys in " << keyFile << ".\n";
            return 0;
        }

        for (const Credential &credential : credentials)
        {
            std::cout << credential.name << '\n';
        }
        return 0;
    }

    if (options.add)
    {
        std::string input;
        if (!readLine("Please enter your token: ", input, stdinIsTty()))
        {
            std::cerr << "error: no key provided\n";
            return 1;
        }

        std::string secret;
        if (!addCredential(keyFile, options.name, input, secret))
        {
            return 1;
        }
        std::cout << "Saved '" << options.name << "' to " << keyFile << ".\n";

        std::string token;
        std::string error;
        if (!computeToken(secret, token, error))
        {
            std::cerr << "error: invalid Base32 key: " << error << '\n';
            return 1;
        }
        if (options.copy && !copyOrWarn(token))
        {
            return 1;
        }
        std::cout << "your dynamic token:" << token << std::endl;
        return 0;
    }

    if (options.find)
    {
        if (!fileExists(keyFile))
        {
            std::cerr << "error: key file not found: " << keyFile << '\n';
            return 1;
        }

        std::vector<Credential> credentials;
        if (!loadCredentials(keyFile, credentials))
        {
            return 1;
        }

        const Credential *credential = findCredential(credentials, options.name);
        if (credential == nullptr)
        {
            std::cerr << "error: name '" << options.name << "' not found in " << keyFile << '\n';
            return 1;
        }

        std::string token;
        std::string error;
        if (!computeToken(credential->secret, token, error))
        {
            std::cerr << "error: invalid Base32 key: " << error << '\n';
            return 1;
        }
        if (options.copy && !copyOrWarn(token))
        {
            return 1;
        }

        std::cout << "your dynamic token:" << token << std::endl;
        if (countdownWanted(options))
        {
            showCountdown();
        }
        return 0;
    }

    return 0;
}

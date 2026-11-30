// A stand-in for Chrome in the sign-in tests: speaks the DevTools protocol over --remote-debugging-pipe
// (commands on fd 3, answers on fd 4, each message ends with NUL) the way ChromeSignin drives it. It opens
// no window and no network connection. FAKE_CHROME_MODE picks the behaviour:
//   signin       (default) a blank page, the portal opens, the page gives FAKE_CHROME_CSRF and a cookie;
//   exit         ends at once (Chrome refused to start: e.g. the profile is in use);
//   attach-error / navigate-error / navigate-failed / tab-closed / no-session: the matching refusal;
//   late-csrf    the first page probes give no token, the third gives FAKE_CHROME_CSRF;
//   oversized    answers the first command with more than the frame limit;
//   eof          closes the reply channel and waits for Browser.close on the command channel.
// FAKE_CHROME_LOG, when set, gets each received method on its own line.

#include <unistd.h>

#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {

std::string env(const char *name, const char *fallback = "")
{
    const char *value = std::getenv(name);
    return value ? value : fallback;
}

void sendFrame(const std::string &message)
{
    std::string frame = message;
    frame.push_back('\0');
    const char *data = frame.data();
    size_t left = frame.size();
    while (left > 0) {
        const ssize_t written = ::write(4, data, left);
        if (written < 0 && errno == EINTR)
            continue;
        if (written <= 0)
            std::exit(3);
        data += written;
        left -= static_cast<size_t>(written);
    }
}

std::string field(const std::string &message, const std::string &name)
{
    const std::string key = "\"" + name + "\":";
    const auto at = message.find(key);
    if (at == std::string::npos)
        return {};
    auto begin = at + key.size();
    if (message[begin] == '"') {
        const auto end = message.find('"', begin + 1);
        return message.substr(begin + 1, end - begin - 1);
    }
    auto end = begin;
    while (end < message.size() && (std::isdigit(static_cast<unsigned char>(message[end])) || message[end] == '-'))
        ++end;
    return message.substr(begin, end - begin);
}

} // namespace

int main()
{
    const std::string mode = env("FAKE_CHROME_MODE", "signin");
    const std::string csrf = env("FAKE_CHROME_CSRF", "0123456789abcdef0123456789abcdef");
    const std::string log = env("FAKE_CHROME_LOG");
    if (mode == "exit")
        return 21;
    int probes = 0;
    std::string buffer;
    char chunk[4096];
    for (;;) {
        const ssize_t count = ::read(3, chunk, sizeof(chunk));
        if (count < 0 && errno == EINTR)
            continue;
        if (count <= 0)
            return 0;
        buffer.append(chunk, static_cast<size_t>(count));
        size_t end;
        while ((end = buffer.find('\0')) != std::string::npos) {
            const std::string message = buffer.substr(0, end);
            buffer.erase(0, end + 1);
            const std::string id = field(message, "id");
            const std::string method = field(message, "method");
            if (!log.empty()) {
                if (FILE *file = std::fopen(log.c_str(), "a")) {
                    std::fprintf(file, "%s\n", method.c_str());
                    std::fclose(file);
                }
            }
            const std::string head = "{\"id\":" + id + ",";
            if (mode == "oversized") {
                sendFrame(head + "\"result\":{\"pad\":\"" + std::string(5 * 1024 * 1024, 'x') + "\"}}");
                continue;
            }
            if (method == "Browser.close")
                return 0;
            if (method == "Target.getTargets") {
                if (mode == "eof") {
                    ::close(4);
                    continue;
                }
                sendFrame(head + "\"result\":{\"targetInfos\":[{\"type\":\"service_worker\",\"url\":\"about:blank\","
                                 "\"targetId\":\"W\"},{\"type\":\"page\",\"url\":\"about:blank\",\"targetId\":\"T1\"}]}}");
            } else if (method == "Target.attachToTarget") {
                if (mode == "attach-error")
                    sendFrame(head + "\"error\":{\"code\":-32000,\"message\":\"No target\"}}");
                else if (mode == "no-session")
                    sendFrame(head + "\"result\":{}}");
                else
                    sendFrame(head + "\"result\":{\"sessionId\":\"S1\"}}");
            } else if (method == "Page.navigate") {
                if (mode == "navigate-error")
                    sendFrame(head + "\"error\":{\"code\":-32000,\"message\":\"Cannot navigate\"}}");
                else if (mode == "navigate-failed")
                    sendFrame(head + "\"result\":{\"frameId\":\"F\",\"errorText\":\"net::ERR_NAME_NOT_RESOLVED\"}}");
                else
                    sendFrame(head + "\"result\":{\"frameId\":\"F\"}}");
            } else if (method == "Runtime.evaluate") {
                ++probes;
                if (mode == "tab-closed")
                    sendFrame(head + "\"error\":{\"code\":-32001,\"message\":\"Session closed\"}}");
                else if (mode == "late-csrf" && probes < 3)
                    sendFrame(head + "\"result\":{\"result\":{\"type\":\"string\",\"value\":\"\"}}}");
                else
                    sendFrame(head + "\"result\":{\"result\":{\"type\":\"string\",\"value\":\"" + csrf + "\"}}}");
            } else if (method == "Network.getCookies") {
                sendFrame(head + "\"result\":{\"cookies\":[{\"name\":\"BITRIX_SM_UIDH\",\"value\":\"synthetic\","
                                 "\"domain\":\"127.0.0.1\",\"path\":\"/\",\"secure\":true,\"httpOnly\":true,"
                                 "\"expires\":-1},{\"name\":\"PHPSESSID\",\"value\":\"fake-session\","
                                 "\"domain\":\"127.0.0.1\",\"path\":\"/\",\"secure\":true,\"expires\":-1}]}}");
            } else {
                sendFrame(head + "\"result\":{}}");
            }
        }
    }
}

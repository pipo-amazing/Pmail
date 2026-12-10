
#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <filesystem>
#include <ctime>
#include <cstdlib>
#include <cstring>
#include <csignal>
#include <atomic>
#include <algorithm>
#include <iterator>

#include <unistd.h>
#include <fcntl.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <sys/time.h>

using namespace std;
namespace fs = std::filesystem;

const string HOME = getenv("HOME") ? getenv("HOME") : ".";
const string DIR = HOME + "/.pmail";
const string CONTACTS = DIR + "/contacts.txt";
const string INBOX = DIR + "/inbox";
const string PIDFILE = DIR + "/server.pid";
const string NOTIFY = DIR + "/notify";
const string SERVERINFO = DIR + "/server.info";

atomic<int> mailCounter(0);

void setup() {
    fs::create_directories(INBOX);

    if (!fs::exists(CONTACTS)) {
        std::ofstream file(CONTACTS);
    }
    if (!fs::exists(NOTIFY))
        ofstream(NOTIFY) << "off";
}

string hexEncode(const string& s) {
    const char* h = "0123456789ABCDEF";
    string out;

    for (unsigned char c : s) {
        out += h[c >> 4];
        out += h[c & 15];
    }

    return out;
}

string hexDecode(const string& s) {
    string out;

    for (size_t i = 0; i + 1 < s.size(); i += 2) {
        try {
            out += char(stoi(s.substr(i, 2), nullptr, 16));
        } catch (...) {
            return "";
        }
    }

    return out;
}

vector<string> split(const string& s, char delimiter) {
    vector<string> result;
    string item;
    stringstream ss(s);

    while (getline(ss, item, delimiter))
        result.push_back(item);

    return result;
}

string jsonEscape(const string& s) {
    string out;

    for (char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default: out += c;
        }
    }

    return out;
}

string jsonGet(const string& json, const string& key) {
    string marker = "\"" + key + "\"";
    size_t p = json.find(marker);

    if (p == string::npos) return "";

    p = json.find(':', p + marker.size());
    if (p == string::npos) return "";

    p = json.find('"', p + 1);
    if (p == string::npos) return "";

    string out;
    bool escaped = false;

    for (size_t i = p + 1; i < json.size(); ++i) {
        char c = json[i];

        if (escaped) {
            switch (c) {
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                default: out += c;
            }

            escaped = false;
        }
        else if (c == '\\') {
            escaped = true;
        }
        else if (c == '"') {
            return out;
        }
        else {
            out += c;
        }
    }

    return "";
}

string now() {
    return to_string((long long)time(nullptr));
}

string timeAgo(long long seconds) {
    if (seconds < 60)
        return to_string(seconds) + "s ago";

    if (seconds < 3600)
        return to_string(seconds / 60) + "m ago";

    if (seconds < 86400)
        return to_string(seconds / 3600) + "h ago";

    return to_string(seconds / 86400) + "d ago";
}

struct Contact {
    string ip;
    string name;
    int port = 8765;
    int family = AF_UNSPEC;
};

int ipFamily(const string& ip) {
    in_addr ipv4{};
    in6_addr ipv6{};

    if (inet_pton(AF_INET, ip.c_str(), &ipv4) == 1) return AF_INET;
    if (inet_pton(AF_INET6, ip.c_str(), &ipv6) == 1) return AF_INET6;
    return AF_UNSPEC;
}

bool parsePort(const string& text, int& port) {
    try {
        size_t used = 0;
        int value = stoi(text, &used);
        if (used != text.size() || value < 1 || value > 65535) return false;
        port = value;
        return true;
    } catch (...) {
        return false;
    }
}

bool loadContact(const string& username, Contact& contact) {
    ifstream file(CONTACTS);
    string line;

    while (getline(file, line)) {
        auto v = split(line, '\t');
        if (v.size() < 2 || hexDecode(v[1]) != username) continue;

        contact.ip = hexDecode(v[0]);
        contact.name = username;
        contact.family = ipFamily(contact.ip);
        contact.port = 8765;

        if (v.size() >= 3) parsePort(v[2], contact.port);
        return contact.family != AF_UNSPEC;
    }

    return false;
}

bool validIP(const string& ip) {
    in_addr ipv4{};
    in6_addr ipv6{};

    return inet_pton(AF_INET, ip.c_str(), &ipv4) == 1 ||
           inet_pton(AF_INET6, ip.c_str(), &ipv6) == 1;
}

void addContact(const string& type, const string& ip, const string& portText, const string& name) {
    int port = 0;
    int family = ipFamily(ip);
    int expected = type == "4" ? AF_INET : type == "6" ? AF_INET6 : AF_UNSPEC;

    if (family == AF_UNSPEC || family != expected || !parsePort(portText, port) ||
        name.empty() || name.find_first_of("\t\r\n") != string::npos) {
        cout << "Invalid IPvType, IP, port, or username.\n";
        return;
    }

    ifstream in(CONTACTS);
    string line;

    while (getline(in, line)) {
        auto v = split(line, '\t');
        if (v.size() >= 2 && hexDecode(v[1]) == name) {
            cout << "Username already exists.\n";
            return;
        }
    }

    ofstream out(CONTACTS, ios::app);
    out << hexEncode(ip) << '\t' << hexEncode(name) << '\t' << port << '\n';
    cout << "Contact added.\n";
}

void editContact(const string& oldName, const string& newName) {
    if (newName.empty() || newName.find_first_of("\t\r\n") != string::npos) {
        cout << "Invalid username.\n";
        return;
    }

    ifstream in(CONTACTS);
    vector<string> lines;
    string line;
    bool found = false;

    while (getline(in, line)) {
        auto v = split(line, '\t');
        if (v.size() >= 2 && hexDecode(v[1]) == oldName) {
            v[1] = hexEncode(newName);
            line = v[0] + "\t" + v[1];
            if (v.size() >= 3) line += "\t" + v[2];
            found = true;
        }
        lines.push_back(line);
    }

    if (!found) {
        cout << "Contact not found.\n";
        return;
    }

    ofstream out(CONTACTS);
    for (const auto& item : lines) out << item << '\n';
    cout << "Contact updated.\n";
}

void editContactIP(const string& oldIP, const string& newIP) {
    int family = ipFamily(newIP);
    if (family == AF_UNSPEC || ipFamily(oldIP) == AF_UNSPEC) {
        cout << "Invalid old or new IP address.\n";
        return;
    }

    ifstream in(CONTACTS);
    vector<string> lines;
    string line;
    bool found = false;

    while (getline(in, line)) {
        auto v = split(line, '\t');
        if (!v.empty() && hexDecode(v[0]) == oldIP) {
            v[0] = hexEncode(newIP);
            line = v[0];
            for (size_t i = 1; i < v.size(); ++i) line += "\t" + v[i];
            found = true;
        }
        lines.push_back(line);
    }

    if (!found) {
        cout << "Contact IP not found.\n";
        return;
    }

    ofstream out(CONTACTS);
    for (const auto& item : lines) out << item << '\n';
    cout << "Contact IP updated.\n";
}

void deleteMember(const string& name) {
    ifstream in(CONTACTS);
    vector<string> lines;
    string line;
    bool found = false;

    while (getline(in, line)) {
        auto v = split(line, '\t');
        if (v.size() >= 2 && hexDecode(v[1]) == name) {
            found = true;
            continue;
        }
        lines.push_back(line);
    }

    if (!found) {
        cout << "Contact not found.\n";
        return;
    }

    ofstream out(CONTACTS);
    for (const auto& item : lines) out << item << '\n';
    cout << "Contact deleted.\n";
}

const string RESET = "\033[0m";
const string BOLD = "\033[1m";
const string DIM = "\033[2m";
const string CYAN = "\033[36m";
const string GREEN = "\033[32m";
const string YELLOW = "\033[33m";
const string RED = "\033[31m";

string fitText(const string& value, size_t width) {
    if (value.size() <= width) return value + string(width - value.size(), ' ');
    if (width <= 3) return value.substr(0, width);
    return value.substr(0, width - 3) + "...";
}

string contactNameByIP(const string& ip) {
    ifstream in(CONTACTS);
    string line;
    while (getline(in, line)) {
        auto v = split(line, '\t');
        if (v.size() >= 2 && hexDecode(v[0]) == ip)
            return hexDecode(v[1]);
    }
    return "";
}

string formatTime(const string& timestamp) {
    try {
        time_t value = (time_t)stoll(timestamp);
        tm* local = localtime(&value);
        if (!local) return timestamp;
        char buffer[32]{};
        strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", local);
        return buffer;
    } catch (...) {
        return timestamp;
    }
}

void listMembers() {
    ifstream in(CONTACTS);
    string line;
    struct Row { string name, ip, type, port; };
    vector<Row> rows;

    while (getline(in, line)) {
        auto v = split(line, '\t');
        if (v.size() < 2) continue;
        int port = 8765;
        if (v.size() >= 3) parsePort(v[2], port);
        string ip = hexDecode(v[0]);
        rows.push_back({hexDecode(v[1]), ip,
            ipFamily(ip) == AF_INET6 ? "IPv6" : "IPv4", to_string(port)});
    }

    cout << CYAN << BOLD
         << "┌─ PMAIL / CONTACTS " << DIM << "──────────────────────────────────────────────┐" << RESET << '\n';
    cout << "  " << BOLD << rows.size() << " contacts" << RESET << '\n';
    cout << CYAN << "├──────────────────────┬────────────────────────────────┬──────┬───────┤" << RESET << '\n';
    cout << CYAN << "│" << RESET << BOLD << " NAME                 " << RESET
         << CYAN << "│" << RESET << BOLD << " IP ADDRESS                     " << RESET
         << CYAN << "│" << RESET << BOLD << " TYPE " << RESET
         << CYAN << "│" << RESET << BOLD << " PORT  " << RESET << CYAN << "│" << RESET << '\n';
    cout << CYAN << "├──────────────────────┼────────────────────────────────┼──────┼───────┤" << RESET << '\n';

    if (rows.empty())
        cout << CYAN << "│" << RESET << " " << fitText("No contacts yet", 20) << CYAN << "│" << RESET
             << " " << fitText("-", 30) << CYAN << "│" << RESET
             << " " << fitText("-", 4) << CYAN << "│" << RESET
             << " " << fitText("-", 5) << CYAN << "│" << RESET << '\n';

    for (const auto& row : rows) {
        cout << CYAN << "│" << RESET << " " << fitText(row.name, 20) << CYAN << "│" << RESET
             << " " << fitText(row.ip, 30) << CYAN << "│" << RESET
             << " " << fitText(row.type, 4) << CYAN << "│" << RESET
             << " " << fitText(row.port, 5) << CYAN << "│" << RESET << '\n';
    }
    cout << CYAN << "└──────────────────────┴────────────────────────────────┴──────┴───────┘" << RESET << '\n';
}

string localIP(int fd) {
    sockaddr_storage addr{};
    socklen_t len = sizeof(addr);

    if (getsockname(fd, (sockaddr*)&addr, &len) != 0)
        return "";

    char buffer[INET6_ADDRSTRLEN]{};

    if (addr.ss_family == AF_INET) {
        auto* ipv4 = (sockaddr_in*)&addr;
        inet_ntop(AF_INET, &ipv4->sin_addr, buffer, sizeof(buffer));
    }
    else if (addr.ss_family == AF_INET6) {
        auto* ipv6 = (sockaddr_in6*)&addr;
        inet_ntop(AF_INET6, &ipv6->sin6_addr, buffer, sizeof(buffer));
    }
    else {
        return "";
    }

    return buffer;
}

bool sendAll(int fd, const string& data) {
    size_t sent = 0;

    while (sent < data.size()) {
        ssize_t n = send(
            fd,
            data.data() + sent,
            data.size() - sent,
            0
        );

        if (n <= 0)
            return false;

        sent += n;
    }

    return true;
}

bool sendMail(
    const string& ip,
    int portNumber,
    const string& head,
    const string& content
) {
    addrinfo hints{}, *result = nullptr;

    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    string port = to_string(portNumber);

    if (getaddrinfo(ip.c_str(), port.c_str(), &hints, &result) != 0) {
        cout << "Mail bounced: invalid address.\n";
        return false;
    }

    int fd = -1;

    for (addrinfo* address = result; address; address = address->ai_next) {
        int candidate = socket(
            address->ai_family,
            address->ai_socktype,
            address->ai_protocol
        );

        if (candidate < 0)
            continue;

        timeval timeout{8, 0};
        setsockopt(candidate, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        setsockopt(candidate, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));

        if (connect(candidate, address->ai_addr, address->ai_addrlen) == 0) {
            fd = candidate;
            break;
        }

        close(candidate);
    }

    freeaddrinfo(result);

    if (fd < 0) {
        cout << "Mail bounced: connection failed.\n";
        return false;
    }

    string body =
        "{\"head\":\"" + jsonEscape(head) +
        "\",\"content\":\"" + jsonEscape(content) +
        "\",\"sender-ip\":\"" + jsonEscape(localIP(fd)) +
        "\",\"time\":\"" + now() + "\"}";

    string request =
        "POST /mail HTTP/1.1\r\n"
        "Host: " + ip + "\r\n"
        "Content-Type: application/json\r\n"
        "Content-Length: " + to_string(body.size()) + "\r\n"
        "Connection: close\r\n\r\n" +
        body;

    bool sent = sendAll(fd, request);

    char buffer[4096]{};
    string response;

    if (sent) {
        while (true) {
            ssize_t n = recv(fd, buffer, sizeof(buffer), 0);

            if (n <= 0)
                break;

            response.append(buffer, n);

            if (response.size() > 65536)
                break;
        }
    }

    close(fd);

    if (response.find(" 200 ") != string::npos ||
        response.find(" 201 ") != string::npos) {
        cout << "Mail delivered.\n";
        return true;
    }

    cout << "Mail bounced: recipient did not accept the request.\n";
    return false;
}

void saveMail(
    const string& head,
    const string& content,
    const string& senderIP,
    const string& timestamp
) {
    string id =
        "M" + now() + "-" + to_string(++mailCounter);

    string path = INBOX + "/" + id + ".mail";

    ofstream out(path);

    out << id << '\n'
        << hexEncode(head) << '\n'
        << hexEncode(content) << '\n'
        << hexEncode(senderIP) << '\n'
        << timestamp << '\n'
        << "new\n";

    out.close();

    ifstream notify(NOTIFY);
    string mode;
    notify >> mode;

    if (mode == "on") {
        cout << "\n[NEW MAIL] " << id << "\n";
        cout << "From: " << senderIP << "\n";
        cout << "Header: " << head << "\n\n";
        cout.flush();
    }
}

string readRequest(int fd) {
    string data;
    char buffer[4096];

    while (data.find("\r\n\r\n") == string::npos) {
        ssize_t n = recv(fd, buffer, sizeof(buffer), 0);

        if (n <= 0)
            return "";

        data.append(buffer, n);

        if (data.size() > 65536)
            return "";
    }

    size_t headerEnd = data.find("\r\n\r\n");

    string headers = data.substr(0, headerEnd + 4);

    size_t p = headers.find("Content-Length:");

    if (p == string::npos)
        p = headers.find("content-length:");

    size_t length = 0;

    if (p != string::npos) {
        p = headers.find(':', p);
        length = stoul(headers.substr(p + 1));
    }

    size_t bodyStart = headerEnd + 4;

    while (data.size() - bodyStart < length) {
        ssize_t n = recv(fd, buffer, sizeof(buffer), 0);

        if (n <= 0)
            return "";

        data.append(buffer, n);

        if (data.size() > 1024 * 1024)
            return "";
    }

    return data;
}

void respond(int fd, int status, const string& body) {
    string label =
        status == 201 ? "Created" :
        status == 400 ? "Bad Request" :
        status == 404 ? "Not Found" :
        "OK";

    string response =
        "HTTP/1.1 " + to_string(status) + " " + label + "\r\n"
        "Content-Type: application/json\r\n"
        "Content-Length: " + to_string(body.size()) + "\r\n"
        "Connection: close\r\n\r\n" +
        body;

    sendAll(fd, response);
}

void handleClient(int fd) {
    string request = readRequest(fd);

    if (request.empty()) {
        respond(fd, 400, "{}");
        return;
    }

    size_t bodyPos = request.find("\r\n\r\n");

    if (bodyPos == string::npos) {
        respond(fd, 400, "{}");
        return;
    }

    size_t lineEnd = request.find("\r\n");
    string firstLine = request.substr(0, lineEnd);

    string body = request.substr(bodyPos + 4);

    if (firstLine.find("POST /mail ") != 0) {
        respond(fd, 404, "{}");
        return;
    }

    string head = jsonGet(body, "head");
    string content = jsonGet(body, "content");
    string timestamp = jsonGet(body, "time");

    if (head.empty() || timestamp.empty()) {
        respond(fd, 400, "{}");
        return;
    }

    sockaddr_storage peer{};
    socklen_t peerLen = sizeof(peer);
    string senderIP;

    if (getpeername(
        fd,
        (sockaddr*)&peer,
        &peerLen
    ) == 0) {
        char ip[INET6_ADDRSTRLEN]{};

        if (peer.ss_family == AF_INET) {
            auto* ipv4 = (sockaddr_in*)&peer;
            inet_ntop(AF_INET, &ipv4->sin_addr, ip, sizeof(ip));
        }
        else if (peer.ss_family == AF_INET6) {
            auto* ipv6 = (sockaddr_in6*)&peer;

            if (IN6_IS_ADDR_V4MAPPED(&ipv6->sin6_addr)) {
                in_addr mapped{};
                memcpy(&mapped, &ipv6->sin6_addr.s6_addr[12], sizeof(mapped));
                inet_ntop(AF_INET, &mapped, ip, sizeof(ip));
            }
            else {
                inet_ntop(AF_INET6, &ipv6->sin6_addr, ip, sizeof(ip));
            }
        }

        senderIP = ip;
    }

    saveMail(head, content, senderIP, timestamp);

    respond(fd, 201, "{\"status\":\"accepted\"}");
}

void serverLoop(int server) {
    while (true) {
        int client = accept(server, nullptr, nullptr);
        if (client < 0) continue;
        handleClient(client);
        close(client);
    }
}

int createServerSocket(const string& ipType, int port) {
    int family = ipType == "4" ? AF_INET : AF_INET6;
    int server = socket(family, SOCK_STREAM, 0);
    if (server < 0) return -1;

    int reuse = 1;
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));

    if (family == AF_INET6) {
        int ipv6Only = ipType == "6" ? 1 : 0;
        if (setsockopt(server, IPPROTO_IPV6, IPV6_V6ONLY, &ipv6Only, sizeof(ipv6Only)) < 0) {
            close(server);
            return -1;
        }

        sockaddr_in6 address{};
        address.sin6_family = AF_INET6;
        address.sin6_addr = in6addr_any;
        address.sin6_port = htons(port);

        if (::bind(server, (sockaddr*)&address, sizeof(address)) < 0) {
            close(server);
            return -1;
        }
    } else {
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = INADDR_ANY;
        address.sin_port = htons(port);

        if (::bind(server, (sockaddr*)&address, sizeof(address)) < 0) {
            close(server);
            return -1;
        }
    }

    if (listen(server, 20) < 0) {
        close(server);
        return -1;
    }

    return server;
}

void runServer(const string& ipType, const string& portText) {
    if (ipType != "4" && ipType != "6" && ipType != "dual") {
        cout << "IPvType must be 4, 6, or dual.\n";
        return;
    }

    int port = 0;
    if (!parsePort(portText, port)) {
        cout << "Invalid port. Use a number from 1 to 65535.\n";
        return;
    }

    if (fs::exists(PIDFILE)) {
        ifstream in(PIDFILE);
        int oldPID = 0;
        in >> oldPID;
        if (oldPID > 0 && kill(oldPID, 0) == 0) {
            cout << "Server is already running.\n";
            return;
        }
    }

    int server = createServerSocket(ipType, port);
    if (server < 0) {
        cout << "Cannot bind requested IPv" << (ipType == "4" ? "4" : ipType == "6" ? "6" : "4 + IPv6")
             << " listener on port " << port << ".\n";
        return;
    }

    pid_t pid = fork();
    if (pid < 0) {
        close(server);
        cout << "Cannot start server.\n";
        return;
    }

    if (pid > 0) {
        close(server);
        ofstream out(PIDFILE);
        out << pid;
        ofstream info(SERVERINFO);
        info << ipType << '\n' << port << '\n';
        cout << "pmail server started: " << ipType << " on port " << port << ".\n";
        return;
    }

    setsid();
    int nullfd = open("/dev/null", O_RDWR);
    if (nullfd >= 0) {
        dup2(nullfd, STDIN_FILENO);
        dup2(nullfd, STDOUT_FILENO);
        dup2(nullfd, STDERR_FILENO);
        if (nullfd > STDERR_FILENO) close(nullfd);
    }

    serverLoop(server);
}

void showWhere() {
    ifstream pidFile(PIDFILE);
    int pid = 0;
    pidFile >> pid;

    if (pid <= 0 || kill(pid, 0) != 0) {
        cout << "Pmail server is not running.\n";
        return;
    }

    ifstream info(SERVERINFO);
    string type, port;
    getline(info, type);
    getline(info, port);

    cout << "Pmail server is running\n"
         << "IPvType: " << (type.empty() ? "unknown" : type) << '\n'
         << "Port: " << (port.empty() ? "unknown" : port) << '\n'
         << "PID: " << pid << '\n'
         << "Bind: " << (type == "4" ? "0.0.0.0" : type == "6" ? "::" : "0.0.0.0 + :: (dual-stack)") << '\n';
}

void closeServer() {
    ifstream in(PIDFILE);

    int pid = 0;
    in >> pid;

    if (pid <= 0 || kill(pid, 0) != 0) {
        fs::remove(PIDFILE);
        cout << "Server is not running.\n";
        return;
    }

    kill(pid, SIGTERM);
    fs::remove(PIDFILE);
    fs::remove(SERVERINFO);

    cout << "Server closed.\n";
}

long long parseDuration(string s) {
    if (s.empty()) return 0;
    if (s.front() == '-') s.erase(s.begin());
    if (s.size() < 2) return -1;

    char unit = s.back();
    s.pop_back();

    try {
        size_t used = 0;
        long long n = stoll(s, &used);
        if (used != s.size() || n < 0) return -1;
        if (unit == 's') return n;
        if (unit == 'm') return n * 60;
        if (unit == 'h') return n * 3600;
        if (unit == 'd') return n * 86400;
    } catch (...) {}
    return -1;
}

long long parseDurationParts(string unit, string amount) {
    if (!unit.empty() && unit.front() == '-') unit.erase(unit.begin());
    if (unit.size() != 1) return -1;

    try {
        size_t used = 0;
        long long n = stoll(amount, &used);
        if (used != amount.size()) return -1;
        if (n < 0) n = -n;
        if (unit == "s") return n;
        if (unit == "m") return n * 60;
        if (unit == "h") return n * 3600;
        if (unit == "d") return n * 86400;
    } catch (...) {}
    return -1;
}

void listInbox(bool onlyNew, long long duration, bool onlyUnopened = false) {
    struct MailRow {
        fs::path path;
        string id, head, sender, timestamp, status;
        long long time = 0;
    };
    vector<MailRow> rows;

    for (const auto& entry : fs::directory_iterator(INBOX)) {
        if (entry.path().extension() != ".mail") continue;
        ifstream in(entry.path());
        MailRow row;
        row.path = entry.path();
        string encodedContent, encodedSender;
        getline(in, row.id);
        getline(in, row.head);
        getline(in, encodedContent);
        getline(in, encodedSender);
        getline(in, row.timestamp);
        getline(in, row.status);
        row.head = hexDecode(row.head);
        row.sender = hexDecode(encodedSender);
        try { row.time = stoll(row.timestamp); } catch (...) {}
        if (onlyNew && row.status != "new") continue;
        if (duration > 0 && row.time < (long long)time(nullptr) - duration) continue;
        rows.push_back(row);
    }

    sort(rows.begin(), rows.end(), [](const MailRow& a, const MailRow& b) {
        return a.time > b.time;
    });

    size_t unread = 0;
    for (const auto& row : rows) if (row.status == "new") ++unread;

    cout << CYAN << BOLD
         << "┌─ PMAIL / INBOX " << DIM << "────────────────────────────────────────────────────┐" << RESET << '\n';
    cout << "  " << BOLD << rows.size() << " messages" << RESET
         << "   " << GREEN << unread << " unread" << RESET;
    if (onlyUnopened) cout << "   " << YELLOW << "UNOPENED ONLY" << RESET;
    else if (onlyNew) cout << "   " << YELLOW << "UNREAD ONLY" << RESET;
    cout << '\n';
    cout << CYAN << "├──────────────────────┬────────────────────────────┬──────────────────┬───────────┤" << RESET << '\n';
    cout << CYAN << "│" << RESET << BOLD << " MAIL ID              " << RESET
         << CYAN << "│" << RESET << BOLD << " HEADER                   " << RESET
         << CYAN << "│" << RESET << BOLD << " FROM             " << RESET
         << CYAN << "│" << RESET << BOLD << " WHEN      " << RESET << CYAN << "│" << RESET << '\n';
    cout << CYAN << "├──────────────────────┼────────────────────────────┼──────────────────┼───────────┤" << RESET << '\n';

    if (rows.empty()) {
        cout << CYAN << "│" << RESET << " " << fitText("Inbox is empty", 20) << CYAN << "│" << RESET
             << " " << fitText("-", 26) << CYAN << "│" << RESET
             << " " << fitText("-", 16) << CYAN << "│" << RESET
             << " " << fitText("-", 9) << CYAN << "│" << RESET << '\n';
    }

    for (const auto& row : rows) {
        string known = contactNameByIP(row.sender);
        string from = known.empty() ? row.sender : known;
        string when = timeAgo(max(0LL, (long long)time(nullptr) - row.time));
        cout << CYAN << "│" << RESET << " " << fitText(row.id, 20) << CYAN << "│" << RESET
             << " " << fitText(row.head, 26) << CYAN << "│" << RESET
             << " " << (row.status == "new" ? YELLOW : "") << fitText(from, 16) << RESET << CYAN << "│" << RESET
             << " " << fitText(when, 9) << CYAN << "│" << RESET << '\n';
    }
    cout << CYAN << "└──────────────────────┴────────────────────────────┴──────────────────┴───────────┘" << RESET << '\n';
    cout << DIM << "  Open a message: pmail -open <mailID>" << RESET << '\n';
}

vector<string> inboxSnapshot() {
    vector<string> snapshot;

    for (const auto& entry : fs::directory_iterator(INBOX)) {
        if (entry.path().extension() != ".mail") continue;

        ifstream in(entry.path(), ios::binary);
        string content((istreambuf_iterator<char>(in)), istreambuf_iterator<char>());
        snapshot.push_back(entry.path().filename().string() + "\n" + content);
    }

    sort(snapshot.begin(), snapshot.end());
    return snapshot;
}

void waitInbox() {
    vector<string> previous = inboxSnapshot();

    cout << "\033[2J\033[H";
    listInbox(false, 0);
    cout << DIM << "  Waiting for new mail... Press Ctrl+C to exit." << RESET << '\n';
    cout.flush();

    while (true) {
        usleep(500000);

        vector<string> current = inboxSnapshot();
        if (current == previous) continue;

        previous = current;
        cout << "\033[2J\033[H";
        listInbox(false, 0);
        cout << DIM << "  Waiting for new mail... Press Ctrl+C to exit." << RESET << '\n';
        cout.flush();
    }
}

void openMail(const string& mailID) {
    fs::path path = fs::path(INBOX) / (mailID + ".mail");
    if (!fs::exists(path)) {
        cout << RED << "Mail not found: " << mailID << RESET << '\n';
        return;
    }

    ifstream in(path);
    string id, head, content, sender, timestamp, status;
    getline(in, id);
    getline(in, head);
    getline(in, content);
    getline(in, sender);
    getline(in, timestamp);
    getline(in, status);
    in.close();

    string senderIP = hexDecode(sender);
    string knownName = contactNameByIP(senderIP);
    int family = ipFamily(senderIP);
    long long sentAt = 0;
    try { sentAt = stoll(timestamp); } catch (...) {}

    cout << CYAN << BOLD
         << "┌─ PMAIL / MESSAGE " << DIM << "────────────────────────────────────────────────────┐" << RESET << '\n';
    cout << "  " << BOLD << "MAIL ID" << RESET << "    " << id << '\n';
    cout << "  " << BOLD << "FROM" << RESET << "       ";
    if (!knownName.empty()) cout << GREEN << knownName << RESET << "  ";
    cout << senderIP << '\n';
    cout << "  " << BOLD << "IP TYPE" << RESET << "    "
         << (family == AF_INET6 ? "IPv6" : family == AF_INET ? "IPv4" : "Unknown") << '\n';
    cout << "  " << BOLD << "RECEIVED" << RESET << "   " << formatTime(timestamp);
    if (sentAt > 0) cout << "  " << DIM << "(" << timeAgo(max(0LL, (long long)time(nullptr) - sentAt)) << ")" << RESET;
    cout << '\n';
    cout << "  " << BOLD << "STATUS" << RESET << "     "
         << (status == "new" ? YELLOW + string("UNREAD") + RESET : GREEN + string("READ") + RESET) << '\n';
    cout << CYAN << "├──────────────────────────────────────────────────────────────────────┤" << RESET << '\n';
    cout << "  " << BOLD << "HEADER" << RESET << '\n';
    cout << "  " << hexDecode(head) << '\n';
    cout << CYAN << "├──────────────────────────────────────────────────────────────────────┤" << RESET << '\n';
    cout << "  " << BOLD << "CONTENT" << RESET << '\n';
    cout << "  " << hexDecode(content) << '\n';
    cout << CYAN << "└──────────────────────────────────────────────────────────────────────┘" << RESET << '\n';

    if (status == "new") {
        ofstream out(path, ios::trunc);
        out << id << '\n' << head << '\n' << content << '\n'
            << sender << '\n' << timestamp << '\n' << "read\n";
    }
}

void deleteMail(const string& id) {
    fs::path path = fs::path(INBOX) / (id + ".mail");

    if (!fs::exists(path)) {
        cout << "Mail not found.\n";
        return;
    }

    fs::remove(path);

    cout << "Mail deleted successfully.\n";
}

void notification(const string& mode) {
    if (mode != "on" && mode != "off") {
        cout << "Use: pmail -noti -on or -off\n";
        return;
    }

    ofstream out(NOTIFY);
    out << mode;

    cout << "Notification " << mode << ".\n";
}

void help() {
    cout <<
    "pmail - Personal IP Mail\n\n"
    "General:\n"
    "  pmail --help | -help | -h\n"
    "  pmail --version | -ver | -v\n"
    "  pmail -where (alias: -whare)\n\n"
    "Mail:\n"
    "  pmail \"username\" \"header\" \"content\"\n"
    "  pmail -n <4|6> <IP> <port> \"header\" \"content\"\n"
    "  pmail -ls -inbox\n"
    "  pmail -wait\n"
    "  pmail -ls -inbox -new\n"
    "  pmail -ls -inbox -unopen\n"
    "  pmail -ls -inbox -30m   (also: 2h, 7d, 60s)\n"
    "  pmail -open <mailID>\n"
    "  pmail -del \"mailID\"\n\n"
    "Contacts:\n"
    "  pmail -ls -mem\n"
    "  pmail -add <4|6> <IP> <port> \"username\"\n"
    "  pmail -edit -member \"old_name\" \"new_name\"\n"
    "  pmail -edit -member -ip \"old_ip\" \"new_ip\"\n"
    "  pmail -del -member \"name\"\n\n"
    "Server:\n"
    "  pmail -run <4|6|dual> <port>\n"
    "  pmail -close\n"
    "  pmail -noti -on | -off\n\n"
    "dual accepts IPv4 and IPv6 on the same port.\n"
    "Time units: s, m, h, d\n";
}

int main(int argc, char* argv[]) {
    setup();

    if (argc < 2) {
        help();
        return 0;
    }

    string cmd = argv[1];

    if (cmd == "--version" || cmd == "-version" || cmd == "-ver" || cmd == "-v") {
        cout << "pmail v-1.4.0\n";
        return 0;
    }

    if (cmd == "--help" || cmd == "-help" || cmd == "-h") {
        help();
        return 0;
    }

    if (cmd == "-where" || cmd == "-whare") {
        showWhere();
        return 0;
    }

    if (cmd == "-add" && argc == 6) {
        addContact(argv[2], argv[3], argv[4], argv[5]);
        return 0;
    }

    if (cmd == "-edit" && argc == 5 && string(argv[2]) == "-member") {
        editContact(argv[3], argv[4]);
        return 0;
    }

    if (cmd == "-edit" && argc == 6 && string(argv[2]) == "-member" &&
        string(argv[3]) == "-ip") {
        editContactIP(argv[4], argv[5]);
        return 0;
    }

    if (cmd == "-del" && argc == 4 && string(argv[2]) == "-member") {
        deleteMember(argv[3]);
        return 0;
    }

    if (cmd == "-del" && argc == 3) {
        deleteMail(argv[2]);
        return 0;
    }

    if (cmd == "-open" && argc == 3) {
        openMail(argv[2]);
        return 0;
    }

    if (cmd == "-wait" && argc == 2) {
        waitInbox();
        return 0;
    }

    if (cmd == "-close") {
        closeServer();
        return 0;
    }

    if (cmd == "-run" && argc == 4) {
        runServer(argv[2], argv[3]);
        return 0;
    }

    if (cmd == "-noti" && argc == 3) {
        string mode = argv[2];
        if (mode == "-on") notification("on");
        else if (mode == "-off") notification("off");
        else notification("");
        return 0;
    }

    if (cmd == "-ls" && argc >= 3) {
        string target = argv[2];

        if (target == "-mem" || target == "-member") {
            listMembers();
            return 0;
        }

        if (target == "-inbox") {
            bool onlyNew = false;
            bool onlyUnopened = false;
            long long duration = 0;

            if (argc >= 4) {
                string arg = argv[3];
                if (arg == "-new") onlyNew = true;
                else if (arg == "-unopen") onlyUnopened = true;
                else if (argc >= 5) duration = parseDurationParts(arg, argv[4]);
                else duration = parseDuration(arg);
            }

            if (duration < 0) {
                cout << "Invalid time. Use -30m or separate unit and amount, e.g. -h -2.\n";
                return 1;
            }

            listInbox(onlyNew || onlyUnopened, duration, onlyUnopened);
            return 0;
        }
    }

    if (cmd == "-n" && argc == 7) {
        string type = argv[2];
        string ip = argv[3];
        int port = 0;
        int expected = type == "4" ? AF_INET : type == "6" ? AF_INET6 : AF_UNSPEC;

        if (expected == AF_UNSPEC || ipFamily(ip) != expected || !parsePort(argv[4], port)) {
            cout << "Invalid IPvType, IP, or port.\n";
            return 1;
        }

        return sendMail(ip, port, argv[5], argv[6]) ? 0 : 1;
    }

    if (argc == 4 && cmd[0] != '-') {
        Contact contact;
        if (!loadContact(cmd, contact)) {
            cout << "Mail bounced: contact not found or invalid.\n";
            return 1;
        }

        return sendMail(contact.ip, contact.port, argv[2], argv[3]) ? 0 : 1;
    }

    help();
    return 1;
}
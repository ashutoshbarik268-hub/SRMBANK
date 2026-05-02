#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <iomanip>
#include <map>
#include <algorithm>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winsock2.h>
#include <ws2tcpip.h>

#pragma comment(lib, "ws2_32.lib")

using namespace std;

// ─── DOMAIN MODEL ────────────────────────────────────────────────────────────

class Account {
public:
    int    accNo;
    string name;
    double balance;
    string type;   // "savings" or "current"
    vector<string> transactions;

    Account() {}
    Account(int a, string n, double b, string t = "savings")
        : accNo(a), name(n), balance(b), type(t) {
        transactions.push_back("Account opened with balance ₹" + format_bal(b));
    }

    static string format_bal(double v) {
        ostringstream ss;
        ss << fixed << setprecision(2) << v;
        return ss.str();
    }

    void deposit(double amt) {
        balance += amt;
        transactions.push_back("Deposited ₹" + format_bal(amt) + " | Balance: ₹" + format_bal(balance));
    }

    bool withdraw(double amt) {
        if (amt > balance) return false;
        balance -= amt;
        transactions.push_back("Withdrew ₹" + format_bal(amt) + " | Balance: ₹" + format_bal(balance));
        return true;
    }
};

vector<Account> bank;
int nextAccNo = 1001;

Account* findAccount(int accNo) {
    for (auto& a : bank)
        if (a.accNo == accNo) return &a;
    return nullptr;
}

// ─── HTTP UTILITIES ───────────────────────────────────────────────────────────

string url_decode(const string& str) {
    string ret;
    for (size_t i = 0; i < str.length(); i++) {
        if (str[i] == '%' && i + 2 < str.length()) {
            int ii;
            sscanf(str.substr(i + 1, 2).c_str(), "%x", &ii);
            ret += static_cast<char>(ii);
            i += 2;
        } else if (str[i] == '+') {
            ret += ' ';
        } else {
            ret += str[i];
        }
    }
    return ret;
}

map<string, string> parse_form(const string& body) {
    map<string, string> params;
    stringstream ss(body);
    string pair;
    while (getline(ss, pair, '&')) {
        size_t eq = pair.find('=');
        if (eq != string::npos)
            params[url_decode(pair.substr(0, eq))] = url_decode(pair.substr(eq + 1));
    }
    return params;
}

map<string, string> parse_url_params(const string& path) {
    map<string, string> params;
    size_t qPos = path.find('?');
    if (qPos == string::npos) return params;
    string query = path.substr(qPos + 1);
    stringstream ss(query);
    string pair;
    while (getline(ss, pair, '&')) {
        size_t eq = pair.find('=');
        if (eq != string::npos)
            params[url_decode(pair.substr(0, eq))] = url_decode(pair.substr(eq + 1));
    }
    return params;
}

string read_file(const string& path) {
    ifstream file(path);
    if (!file.is_open()) return "Error: Cannot open " + path;
    stringstream buf;
    buf << file.rdbuf();
    return buf.str();
}

void replace_all(string& s, const string& from, const string& to) {
    if (from.empty()) return;
    size_t pos = 0;
    while ((pos = s.find(from, pos)) != string::npos) {
        s.replace(pos, from.length(), to);
        pos += to.length();
    }
}

void send_response(SOCKET sock, const string& status, const string& ctype,
                   const string& body, const string& extra = "") {
    ostringstream resp;
    resp << "HTTP/1.1 " << status << "\r\n";
    resp << "Content-Type: " << ctype << "\r\n";
    resp << "Content-Length: " << body.length() << "\r\n";
    if (!extra.empty()) resp << extra << "\r\n";
    resp << "Connection: close\r\n\r\n";
    resp << body;
    string s = resp.str();
    send(sock, s.c_str(), (int)s.length(), 0);
}

// ─── JSON HELPERS (lightweight) ───────────────────────────────────────────────

string json_ok(const string& msg) {
    return "{\"success\":true,\"message\":\"" + msg + "\"}";
}
string json_err(const string& msg) {
    return "{\"success\":false,\"message\":\"" + msg + "\"}";
}
string json_balance(double bal, const string& msg = "") {
    ostringstream ss;
    ss << fixed << setprecision(2) << bal;
    return "{\"success\":true,\"balance\":" + ss.str() + ",\"message\":\"" + msg + "\"}";
}

// ─── ROUTE HANDLERS ───────────────────────────────────────────────────────────

// GET /api/accounts  →  JSON array of all accounts
string api_list_accounts() {
    string arr = "[";
    for (size_t i = 0; i < bank.size(); i++) {
        const auto& a = bank[i];
        if (i) arr += ",";
        arr += "{\"accNo\":" + to_string(a.accNo)
             + ",\"name\":\"" + a.name + "\""
             + ",\"balance\":" + Account::format_bal(a.balance)
             + ",\"type\":\"" + a.type + "\"}";
    }
    arr += "]";
    return arr;
}

// GET /api/account?accNo=XXX  →  JSON with transactions
string api_get_account(int accNo) {
    Account* a = findAccount(accNo);
    if (!a) return json_err("Account not found");
    string txArr = "[";
    for (size_t i = 0; i < a->transactions.size(); i++) {
        if (i) txArr += ",";
        txArr += "\"" + a->transactions[i] + "\"";
    }
    txArr += "]";
    return "{\"success\":true,\"accNo\":" + to_string(a->accNo)
         + ",\"name\":\"" + a->name + "\""
         + ",\"balance\":" + Account::format_bal(a->balance)
         + ",\"type\":\"" + a->type + "\""
         + ",\"transactions\":" + txArr + "}";
}

// POST /api/create  body: name=&balance=&type=
string api_create(const map<string,string>& p) {
    if (p.find("name") == p.end() || p.find("balance") == p.end())
        return json_err("Missing fields");
    string name = p.at("name");
    double bal = stod(p.at("balance"));
    string type = (p.find("type") != p.end()) ? p.at("type") : "savings";
    if (name.empty() || bal < 0) return json_err("Invalid input");
    int accNo = nextAccNo++;
    bank.emplace_back(accNo, name, bal, type);
    return "{\"success\":true,\"accNo\":" + to_string(accNo) + ",\"message\":\"Account created successfully!\"}";
}

// POST /api/deposit  body: accNo=&amount=
string api_deposit(const map<string,string>& p) {
    if (p.find("accNo") == p.end() || p.find("amount") == p.end())
        return json_err("Missing fields");
    int accNo = stoi(p.at("accNo"));
    double amt = stod(p.at("amount"));
    if (amt <= 0) return json_err("Amount must be positive");
    Account* a = findAccount(accNo);
    if (!a) return json_err("Account not found");
    a->deposit(amt);
    return json_balance(a->balance, "Deposited ₹" + Account::format_bal(amt) + " successfully!");
}

// POST /api/withdraw  body: accNo=&amount=
string api_withdraw(const map<string,string>& p) {
    if (p.find("accNo") == p.end() || p.find("amount") == p.end())
        return json_err("Missing fields");
    int accNo = stoi(p.at("accNo"));
    double amt = stod(p.at("amount"));
    if (amt <= 0) return json_err("Amount must be positive");
    Account* a = findAccount(accNo);
    if (!a) return json_err("Account not found");
    if (!a->withdraw(amt)) return json_err("Insufficient balance!");
    return json_balance(a->balance, "Withdrew ₹" + Account::format_bal(amt) + " successfully!");
}

// POST /api/transfer  body: fromAcc=&toAcc=&amount=
string api_transfer(const map<string,string>& p) {
    if (p.find("fromAcc") == p.end() || p.find("toAcc") == p.end() || p.find("amount") == p.end())
        return json_err("Missing fields");
    int from = stoi(p.at("fromAcc"));
    int to   = stoi(p.at("toAcc"));
    double amt = stod(p.at("amount"));
    if (amt <= 0) return json_err("Amount must be positive");
    if (from == to) return json_err("Cannot transfer to same account");
    Account* fa = findAccount(from);
    Account* ta = findAccount(to);
    if (!fa || !ta) return json_err("One or both accounts not found");
    if (!fa->withdraw(amt)) return json_err("Insufficient balance in source account!");
    ta->deposit(amt);
    fa->transactions.back() += " → to Acc#" + to_string(to);
    ta->transactions.back() += " ← from Acc#" + to_string(from);
    return "{\"success\":true,\"fromBalance\":" + Account::format_bal(fa->balance)
         + ",\"message\":\"Transferred ₹" + Account::format_bal(amt)
         + " to " + ta->name + " successfully!\"}";
}

// ─── MAIN ─────────────────────────────────────────────────────────────────────

int main() {
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) { cerr << "WSAStartup failed\n"; return 1; }

    SOCKET server_socket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (server_socket == INVALID_SOCKET) { cerr << "socket() failed\n"; return 1; }

    int opt = 1;
    setsockopt(server_socket, SOL_SOCKET, SO_REUSEADDR, (char*)&opt, sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(8081);

    if (bind(server_socket, (sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR) {
        cerr << "bind() failed\n"; return 1;
    }
    if (listen(server_socket, SOMAXCONN) == SOCKET_ERROR) {
        cerr << "listen() failed\n"; return 1;
    }

    cout << "========================================\n";
    cout << "  Online Banking Server Running...\n";
    cout << "  http://localhost:8081\n";
    cout << "========================================\n";

    char buffer[8192];
    while (true) {
        SOCKET client = accept(server_socket, NULL, NULL);
        if (client == INVALID_SOCKET) continue;

        int bytes = recv(client, buffer, sizeof(buffer) - 1, 0);
        if (bytes > 0) {
            buffer[bytes] = '\0';
            string request(buffer);

            istringstream rs(request);
            string method, path, version;
            rs >> method >> path >> version;

            string base_path = path;
            size_t qPos = path.find('?');
            if (qPos != string::npos) base_path = path.substr(0, qPos);

            // Read POST body
            string body;
            size_t hend = request.find("\r\n\r\n");
            if (method == "POST" && hend != string::npos) {
                string upper = request;
                transform(upper.begin(), upper.end(), upper.begin(), ::toupper);
                size_t clp = upper.find("CONTENT-LENGTH: ");
                int content_length = 0;
                if (clp != string::npos) sscanf(upper.c_str() + clp + 16, "%d", &content_length);
                body = request.substr(hend + 4);
                int got = (int)body.length();
                while (got < content_length) {
                    int extra = recv(client, buffer, sizeof(buffer) - 1, 0);
                    if (extra <= 0) break;
                    buffer[extra] = '\0';
                    body += buffer;
                    got += extra;
                }
            }

            const string JSON = "application/json";
            const string HTML = "text/html";
            const string CSS  = "text/css";
            const string JS   = "application/javascript";
            const string CORS = "Access-Control-Allow-Origin: *\r\nAccess-Control-Allow-Methods: GET, POST, OPTIONS";

            if (method == "OPTIONS") {
                send_response(client, "200 OK", JSON, "", CORS);
            }
            else if (base_path == "/" || base_path == "/index.html") {
                send_response(client, "200 OK", HTML, read_file("templates/index.html"), CORS);
            }
            else if (base_path == "/static/style.css") {
                send_response(client, "200 OK", CSS, read_file("static/style.css"), CORS);
            }
            else if (base_path == "/static/app.js") {
                send_response(client, "200 OK", JS, read_file("static/app.js"), CORS);
            }
            else if (base_path == "/api/accounts" && method == "GET") {
                send_response(client, "200 OK", JSON, api_list_accounts(), CORS);
            }
            else if (base_path == "/api/account" && method == "GET") {
                auto params = parse_url_params(path);
                if (params.find("accNo") == params.end()) {
                    send_response(client, "400 Bad Request", JSON, json_err("accNo required"), CORS);
                } else {
                    send_response(client, "200 OK", JSON, api_get_account(stoi(params["accNo"])), CORS);
                }
            }
            else if (base_path == "/api/create" && method == "POST") {
                send_response(client, "200 OK", JSON, api_create(parse_form(body)), CORS);
            }
            else if (base_path == "/api/deposit" && method == "POST") {
                send_response(client, "200 OK", JSON, api_deposit(parse_form(body)), CORS);
            }
            else if (base_path == "/api/withdraw" && method == "POST") {
                send_response(client, "200 OK", JSON, api_withdraw(parse_form(body)), CORS);
            }
            else if (base_path == "/api/transfer" && method == "POST") {
                send_response(client, "200 OK", JSON, api_transfer(parse_form(body)), CORS);
            }
            else {
                send_response(client, "404 Not Found", JSON, json_err("Route not found"), CORS);
            }
        }
        closesocket(client);
    }

    WSACleanup();
    return 0;
}

// Pulse Hub link (see hub.h).
#include "hub.h"
#include <winhttp.h>
#include <stdio.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <set>
#include <sstream>
#include "json.h"
#include "record.h"
#include "version.h"  // written by build.cmd from VERSION
#pragma comment(lib, "winhttp.lib")

namespace fs = std::filesystem;
using std::string;
using std::wstring;

static fs::path g_data, g_outbox;
static std::mutex g_m;  // guards g_set, g_err and the outbox files
static HubSettings g_set;
static wstring g_err;
static std::atomic<HubStatus> g_status{ HubStatus::NotSet };
static std::atomic<int> g_waiting{ 0 }, g_refused{ 0 }, g_people{ -1 };
static HANDLE g_wake;
static std::atomic<bool> g_wantProfiles{ true };
static std::atomic<int> g_asked{ 0 }, g_done{ 0 };  // syncs asked for, and how many of those have finished
static HWND g_notify;
static UINT g_msg;

static const DWORD kSendEvery = 60 * 1000, kProfilesEvery = 10 * 60 * 1000;

static string utf8(const wstring& w) {
    if (w.empty()) return "";
    string s(WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], (int)s.size(), nullptr, nullptr);
    return s;
}
static wstring wide(const string& s) {
    if (s.empty()) return L"";
    wstring w(MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], (int)w.size());
    return w;
}
static bool readFile(const fs::path& p, string* out) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    std::stringstream ss;
    ss << f.rdbuf();
    *out = ss.str();
    return true;
}
// Written to a temporary file and moved into place, so a crash never leaves half a file.
static bool writeFile(const fs::path& p, const string& text) {
    fs::path tmp = p;
    tmp += L".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) return false;
        f << text;
        if (!f.flush()) return false;
    }
    return MoveFileExW(tmp.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}
static long long nowMs() {
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    return (long long)((((unsigned long long)ft.dwHighDateTime << 32) | ft.dwLowDateTime) / 10000 - 11644473600000ULL);
}
static void setError(const wstring& e) { std::lock_guard<std::mutex> l(g_m); g_err = e; }

// ---- settings
void hubInit(const wstring& dataDir) {
    g_data = dataDir;
    g_outbox = g_data / L"Outbox";
    HubSettings s;
    s.url = PULSE_DEFAULT_HUB;
    s.device = "bike";
    string t;
    if (readFile(g_data / L"settings.txt", &t)) {
        std::istringstream in(t);
        string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.compare(0, 3, "\xEF\xBB\xBF") == 0) line.erase(0, 3);
            if (line.compare(0, 4, "hub=") == 0) s.url = wide(line.substr(4));
            else if (line.compare(0, 7, "device=") == 0) s.device = cleanDeviceName(line.substr(7));
        }
    }
    std::lock_guard<std::mutex> l(g_m);
    g_set = s;
    g_status = s.url.empty() ? HubStatus::NotSet : HubStatus::NotTried;
}

HubSettings hubSettings() { std::lock_guard<std::mutex> l(g_m); return g_set; }

bool hubSaveSettings(HubSettings s) {
    s.url.erase(0, s.url.find_first_not_of(L" \t"));
    s.url.erase(s.url.find_last_not_of(L" \t") + 1);
    while (!s.url.empty() && s.url.back() == L'/') s.url.pop_back();
    s.device = cleanDeviceName(s.device);
    std::error_code ec;
    fs::create_directories(g_data, ec);
    if (!writeFile(g_data / L"settings.txt", "hub=" + utf8(s.url) + "\ndevice=" + s.device + "\n")) return false;
    {
        std::lock_guard<std::mutex> l(g_m);
        bool moved = s.url != g_set.url;
        g_set = s;
        if (moved) { g_status = s.url.empty() ? HubStatus::NotSet : HubStatus::NotTried; g_err.clear(); g_people = -1; }
    }
    hubPoke(true);
    return true;
}

// ---- HTTP
// GET or POST one address under the hub; *status 0 = no answer at all.
static bool request(const wstring& base, const wchar_t* method, const wchar_t* path, const string& body, DWORD* status, string* reply) {
    *status = 0;
    wstring url = base.find(L"://") == wstring::npos ? L"http://" + base : base;
    url += path;
    wchar_t host[256], upath[2048];
    URL_COMPONENTS u = { sizeof u };
    u.lpszHostName = host;
    u.dwHostNameLength = 256;
    u.lpszUrlPath = upath;
    u.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &u)) { setError(L"the address isn't valid"); return false; }
    bool tls = u.nScheme == INTERNET_SCHEME_HTTPS;
    // The hub is on the home network: never through a proxy.
    HINTERNET s = WinHttpOpen(L"pulse-ride", WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    HINTERNET c = nullptr, r = nullptr;
    bool ok = false;
    if (s) {
        WinHttpSetTimeouts(s, 4000, 4000, 15000, 15000);
        c = WinHttpConnect(s, host, u.nPort, 0);
    }
    if (c) r = WinHttpOpenRequest(c, method, upath, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, tls ? WINHTTP_FLAG_SECURE : 0);
    const wchar_t* headers = body.empty() ? L"Accept: application/json\r\n" : L"Accept: application/json\r\nContent-Type: application/json\r\n";
    DWORD len = sizeof *status;
    if (r && WinHttpSendRequest(r, headers, (DWORD)-1L, body.empty() ? WINHTTP_NO_REQUEST_DATA : (LPVOID)body.data(), (DWORD)body.size(),
                                (DWORD)body.size(), 0) &&
        WinHttpReceiveResponse(r, nullptr) &&
        WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, status, &len,
                            WINHTTP_NO_HEADER_INDEX)) {
        reply->clear();
        char buf[16384];
        DWORD n = 0;
        while ((ok = WinHttpReadData(r, buf, sizeof buf, &n) != FALSE) && n && reply->size() < 8000000) reply->append(buf, n);
    } else {
        DWORD e = GetLastError();
        setError(e == ERROR_WINHTTP_NAME_NOT_RESOLVED ? L"no such name on the network"
                 : e == ERROR_WINHTTP_TIMEOUT          ? L"it didn't answer"
                 : e == ERROR_WINHTTP_CANNOT_CONNECT   ? L"nothing answers at that address"
                                                       : L"network error " + std::to_wstring(e));
        *status = 0;
    }
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    if (s) WinHttpCloseHandle(s);
    return ok;
}

// ---- people
// The hub's list, or false for an unusable reply. Only what this app needs is kept; email never comes.
static bool parsePeople(const string& body, std::vector<HubPerson>* out) {
    JVal root;
    if (!parseJson(body, root) || root["profiles"].type != JVal::Arr) return false;
    SYSTEMTIME now;
    GetLocalTime(&now);
    for (auto& v : root["profiles"].a) {
        HubPerson p;
        p.id = v["id"].text();
        if (p.id.empty() || p.id.find_first_not_of("0123456789") != string::npos) continue;
        if (v["status"].isStr() && v["status"].s != "active") continue;
        string name = v["names"]["en"].isStr() && !v["names"]["en"].s.empty() ? v["names"]["en"].s : v["name"].text();
        p.name = wide(name);
        double age = v["age"].number(0), born = v["birth_year"].number(0);
        if (age <= 0 && born > 1900) age = now.wYear - born;
        p.age = age > 0 && age < 120 ? (int)age : 0;
        double kg = v["weight_kg"].number(0);
        p.weight = kg > 0 && kg < 500 ? (int)std::lround(kg) : 0;
        out->push_back(p);
    }
    return true;
}

// ---- outbox
static wstring idFile(const string& id) {
    wstring w;
    for (char c : id) w += (wchar_t)((isalnum((unsigned char)c) || c == '-' || c == '_' || c == '.') ? c : '_');
    return w;
}
static std::set<string> sentIds() {
    std::set<string> ids;
    string t;
    if (readFile(g_outbox / L"sent.txt", &t)) {
        std::istringstream in(t);
        string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (!line.empty()) ids.insert(line);
        }
    }
    return ids;
}
static void markSent(const string& id) {
    FILE* f = _wfopen((g_outbox / L"sent.txt").c_str(), L"ab");
    if (f) { fprintf(f, "%s\n", id.c_str()); fclose(f); }
}
// Waiting rides, oldest first: by the start time at the end of the id.
static std::vector<fs::path> pending() {
    std::vector<fs::path> v;
    std::error_code ec;
    for (auto& e : fs::directory_iterator(g_outbox, ec))
        if (e.path().extension() == L".json") v.push_back(e.path());
    auto when = [](const fs::path& p) {
        wstring s = p.stem().wstring();
        size_t d = s.find_last_of(L'-');
        return d == wstring::npos ? 0LL : _wtoi64(s.c_str() + d + 1);
    };
    std::sort(v.begin(), v.end(), [&](const fs::path& a, const fs::path& b) { return when(a) < when(b); });
    return v;
}
static void count() {
    std::error_code ec;
    int w = 0, r = 0;
    for (auto& e : fs::directory_iterator(g_outbox, ec)) {
        w += e.path().extension() == L".json";
        r += e.path().extension() == L".refused";
    }
    g_waiting = w;
    g_refused = r;
}

// The ride's start as ms since 1970, from its local start time.
static long long startMs(const RideFile& r) {
    SYSTEMTIME local = { (WORD)r.year, (WORD)r.month, 0, (WORD)r.day, (WORD)r.hour, (WORD)r.minute, (WORD)r.second, 0 }, utc;
    FILETIME ft;
    if (!TzSpecificLocalTimeToSystemTime(nullptr, &local, &utc) || !SystemTimeToFileTime(&utc, &ft)) return 0;
    return (long long)((((unsigned long long)ft.dwHighDateTime << 32) | ft.dwLowDateTime) / 10000 - 11644473600000ULL);
}

// Builds the record for one CSV and puts it in the outbox unless it's there or sent already.
static int queue(const fs::path& csv, const Profile& p, const string& device, const std::set<string>& sent) {
    string text;
    RideFile r;
    if (!p.fromHub() || !readFile(csv, &text) || !parseRideCsv(text, &r) || r.simulated) return 0;
    RecordInfo info;
    info.device = device;
    info.appVersion = APP_VERSION;
    info.personId = p.hubId;
    info.personName = utf8(p.name);
    info.age = p.age;
    info.weightKg = p.weight;
    info.startedMs = startMs(r);
    if (info.startedMs <= 0) return 0;
    string id = rideRecordId(info.device, info.startedMs);
    fs::path file = g_outbox / (idFile(id) + L".json");
    std::error_code ec;
    if (sent.count(id) || fs::exists(file, ec)) return 0;
    fs::create_directories(g_outbox, ec);
    return writeFile(file, buildRideRecord(r, info)) ? 1 : 0;
}

bool hubQueueRide(const wstring& csvPath, const Profile& p) {
    string device = hubSettings().device;
    int n;
    {
        std::lock_guard<std::mutex> l(g_m);
        n = queue(csvPath, p, device, sentIds());
    }
    count();
    return n > 0;
}

int hubQueueEarlier(const std::vector<Profile>& profiles) {
    string device = hubSettings().device;
    int n = 0;
    {
        std::lock_guard<std::mutex> l(g_m);
        auto sent = sentIds();
        for (auto& p : profiles) {
            if (!p.fromHub()) continue;
            for (auto& s : listWorkouts(p.name)) n += queue(s.file, p, device, sent);
        }
    }
    count();
    return n;
}

// Sends waiting rides oldest first. False if the hub couldn't be reached or answered with an error.
static bool sendOutbox(const wstring& base) {
    for (auto& f : pending()) {
        string rec;
        {
            std::lock_guard<std::mutex> l(g_m);
            if (!readFile(f, &rec)) continue;
        }
        DWORD status;
        string reply;
        if (!request(base, L"POST", L"/api/v1/workouts", stampDeviceTime(rec, nowMs()), &status, &reply)) return false;
        std::lock_guard<std::mutex> l(g_m);
        std::error_code ec;
        if (status == 200 || status == 201 || status == 202 || status == 204 || status == 409) {
            markSent(recordId(rec));
            fs::remove(f, ec);
        } else if (status == 400 || status == 413 || status == 422) {
            // The hub can't take this one: keep it aside, so it doesn't hold up the rest.
            fs::path aside = f;
            aside.replace_extension(L".refused");
            fs::rename(f, aside, ec);
        } else {
            g_err = L"the hub answered " + std::to_wstring(status);
            return false;
        }
        count();
    }
    return true;
}

// One round: the people if they're due, then the outbox. *people gets a good list, if one came.
static void syncOnce(bool profiles, std::vector<HubPerson>** people) {
    *people = nullptr;
    count();
    wstring base = hubSettings().url;
    if (base.empty()) { g_status = HubStatus::NotSet; return; }
    bool ok = true;
    if (profiles) {
        DWORD status;
        string body;
        ok = request(base, L"GET", L"/api/v1/profiles", "", &status, &body);
        if (ok && status == 200) {
            auto* v = new std::vector<HubPerson>();
            if (parsePeople(body, v)) { *people = v; g_people = (int)v->size(); }
            else { delete v; setError(L"its list of people couldn't be read"); ok = false; }
        } else if (ok) {
            setError(L"the hub answered " + std::to_wstring(status));
            ok = false;
        }
    }
    if (ok) ok = sendOutbox(base);
    g_status = ok ? HubStatus::Ok : HubStatus::Unreachable;
    if (ok) setError(L"");
    count();
}

static DWORD WINAPI hubThread(LPVOID) {
    ULONGLONG lastProfiles = 0;
    for (;;) {
        ULONGLONG now = GetTickCount64();
        int asked = g_asked;  // one asked for from here on gets the next round
        // Until the hub has answered, always ask for the people: a round that asks nothing can't tell whether it's there.
        bool profiles = g_wantProfiles.exchange(false) || !lastProfiles || now - lastProfiles >= kProfilesEvery || g_status != HubStatus::Ok;
        std::vector<HubPerson>* people;
        syncOnce(profiles, &people);
        g_done = asked;
        if (profiles) lastProfiles = now;
        if (people && !PostMessageW(g_notify, g_msg, 0, (LPARAM)people)) delete people;
        WaitForSingleObject(g_wake, kSendEvery);
    }
}

void hubStart(HWND notify, UINT msg) {
    g_notify = notify;
    g_msg = msg;
    g_wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    count();
    CloseHandle(CreateThread(nullptr, 0, hubThread, nullptr, 0, nullptr));
}

void hubPoke(bool profilesToo) {
    if (profilesToo) g_wantProfiles = true;
    g_asked++;
    if (g_wake) SetEvent(g_wake);
}

bool hubBusy() { return g_done < g_asked; }
HubStatus hubStatus() { return g_status; }
wstring hubError() { std::lock_guard<std::mutex> l(g_m); return g_err; }
int hubWaiting() { return g_waiting; }
int hubRefused() { return g_refused; }
int hubPeople() { return g_people; }

int hubSyncNow() {
    std::vector<HubPerson>* people;
    syncOnce(true, &people);
    if (people) { applyHubPeople(*people); delete people; }
    if (g_status == HubStatus::NotSet) return 1;
    if (g_status != HubStatus::Ok) return 2;
    return g_waiting > 0 ? 3 : 0;
}

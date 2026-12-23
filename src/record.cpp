#include "record.h"
#include <stdlib.h>
#include <algorithm>
#include <map>
#include "json.h"
#include "workout.h"

using std::string;

static std::vector<string> splitLines(const string& t) {
    std::vector<string> v;
    size_t a = 0;
    if (t.size() >= 3 && (unsigned char)t[0] == 0xEF && (unsigned char)t[1] == 0xBB && (unsigned char)t[2] == 0xBF) a = 3;
    while (a <= t.size()) {
        size_t b = t.find('\n', a);
        string s = t.substr(a, b == string::npos ? string::npos : b - a);
        if (!s.empty() && s.back() == '\r') s.pop_back();
        v.push_back(s);
        if (b == string::npos) break;
        a = b + 1;
    }
    return v;
}

static std::vector<string> splitCommas(const string& s) {
    std::vector<string> v;
    size_t a = 0;
    for (;;) {
        size_t b = s.find(',', a);
        v.push_back(s.substr(a, b == string::npos ? string::npos : b - a));
        if (b == string::npos) return v;
        a = b + 1;
    }
}

static double toNum(const string& s) { return s.empty() ? 0 : strtod(s.c_str(), nullptr); }

bool parseRideCsv(const string& text, RideFile* r) {
    *r = RideFile();
    auto lines = splitLines(text);
    std::map<string, string> k;
    size_t i = 0;
    for (; i < lines.size() && !lines[i].empty(); i++) {
        size_t c = lines[i].find(',');
        if (c != string::npos) k[lines[i].substr(0, c)] = lines[i].substr(c + 1);
    }
    r->mode = k["mode"];
    if (r->mode.empty() || sscanf(k["start"].c_str(), "%d-%d-%d %d:%d:%d", &r->year, &r->month, &r->day, &r->hour, &r->minute,
                                  &r->second) != 6)
        return false;
    r->program = !k["program"].empty() ? k["program"] : k["route"];
    r->lengthMin = toNum(k["length_min"]);
    r->routeKm = toNum(k["route_km"]);
    r->totalS = toNum(k["total_s"]);
    r->early = k["ended"] == "early";
    r->simulated = k["simulated"] == "1";
    for (i += 2; i < lines.size(); i++) {  // past the blank line and the column names
        auto c = splitCommas(lines[i]);
        if (c.size() < 8) continue;
        RideFile::Row x;
        x.t = atoi(c[0].c_str());
        x.phase = c[1] == "warmup" ? 0 : c[1] == "main" ? 1 : 2;
        x.cadence = toNum(c[2]);
        x.speed = toNum(c[3]);
        x.power = toNum(c[4]);
        x.resistance = atoi(c[5].c_str());
        x.hr = atoi(c[6].c_str());
        x.distM = toNum(c[7]) * 1000;
        if (c.size() >= 10 && !c[8].empty()) { x.hasEle = true; x.ele = toNum(c[8]); }  // routes
        r->rows.push_back(x);
    }
    return true;
}

string rideRecordId(const string& device, long long startedMs) {
    return "ride-" + cleanDeviceName(device) + "-" + std::to_string(startedMs);
}

string cleanDeviceName(const string& s) {
    string o;
    for (char c : s) {
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_') o += c;
        else if (c == ' ' && !o.empty() && o.back() != '-') o += '-';
        if (o.size() >= 40) break;
    }
    while (!o.empty() && o.back() == '-') o.pop_back();
    return o.empty() ? "bike" : o;
}

string buildRideRecord(const RideFile& r, const RecordInfo& info) {
    // The main part's totals, worked out from the per-second rows so old rides and new ones are counted alike.
    double mainS = 0, movingS = 0, kcal = 0, powerSum = 0, cadSum = 0, speedSum = 0, resSum = 0, hrSum = 0, hrN = 0;
    double maxPower = 0, maxCad = 0, maxSpeed = 0, maxHr = 0, climb = 0, distBefore = 0, distEnd = -1, lastEle = 0;
    int maxRes = 0;
    bool haveEle = false;
    double zones[6] = {};
    for (auto& x : r.rows) {
        if (x.phase == 0) distBefore = x.distM;
        if (x.phase != 1) continue;
        mainS += 1;
        if (x.cadence > 0) movingS += 1;
        powerSum += x.power;
        cadSum += x.cadence;
        speedSum += x.speed;
        resSum += x.resistance;
        maxPower = std::max(maxPower, x.power);
        maxCad = std::max(maxCad, x.cadence);
        maxSpeed = std::max(maxSpeed, x.speed);
        maxRes = std::max(maxRes, x.resistance);
        distEnd = x.distM;
        if (info.weightKg > 0) kcal += kcalPerMin(x.power, info.weightKg) / 60;
        if (x.hr > 0) {
            hrSum += x.hr;
            hrN += 1;
            maxHr = std::max(maxHr, (double)x.hr);
            if (info.age > 0) zones[hrZone(x.hr, info.age)] += 1;
        }
        if (x.hasEle) {
            if (haveEle && x.ele > lastEle) climb += x.ele - lastEle;
            lastEle = x.ele;
            haveEle = true;
        }
    }
    double distM = distEnd >= 0 ? std::max(0.0, distEnd - distBefore) : 0;
    auto avg = [&](double sum) { return mainS > 0 ? sum / mainS : 0; };

    string j = "{\"format\":\"pulse.workout/1\"";
    j += ",\"id\":" + jsonQuote(rideRecordId(info.device, info.startedMs));
    j += ",\"app\":\"pulse-ride\",\"app_version\":" + jsonQuote(info.appVersion);
    j += ",\"device\":" + jsonQuote(cleanDeviceName(info.device));
    if (!info.personId.empty()) j += ",\"person\":{\"id\":" + jsonQuote(info.personId) + ",\"name\":" + jsonQuote(info.personName) + "}";
    j += ",\"activity\":\"bike\",\"kind\":\"cardio\",\"units\":\"metric\"";
    j += string(",\"simulated\":") + (r.simulated ? "true" : "false");
    if (r.mode == "Preset")
        j += ",\"program\":{\"kind\":\"plan\",\"name\":" + jsonQuote(r.program) + ",\"length_min\":" + jsonNum(r.lengthMin) + "}";
    else if (r.mode == "Route")
        j += ",\"program\":{\"kind\":\"route\",\"name\":" + jsonQuote(r.program) + ",\"length_km\":" + jsonNum(r.routeKm, 2) + "}";
    else j += ",\"program\":{\"kind\":\"free\"}";
    j += ",\"started_at_ms\":" + std::to_string(info.startedMs);
    j += ",\"duration_s\":" + jsonNum(mainS) + ",\"moving_s\":" + jsonNum(movingS);
    j += string(",\"ended\":\"") + (r.early ? "early" : "complete") + "\"";
    j += ",\"distance_m\":" + jsonNum(distM, 1);
    if (info.weightKg > 0) j += ",\"calories_kcal\":" + jsonNum(kcal, 1);
    if (haveEle) j += ",\"climb_m\":" + jsonNum(climb, 1);
    if (hrN > 0) {
        j += ",\"hr\":{\"avg\":" + jsonNum(hrSum / hrN) + ",\"max\":" + jsonNum(maxHr);
        if (info.age > 0) {
            j += ",\"zone_s\":[";
            for (int z = 0; z < 6; z++) j += (z ? "," : "") + jsonNum(zones[z]);
            j += "],\"max_hr\":" + std::to_string(220 - info.age);
        }
        j += "}";
    } else {
        j += ",\"hr\":null";
    }
    j += ",\"bike\":{\"avg_power_w\":" + jsonNum(avg(powerSum)) + ",\"max_power_w\":" + jsonNum(maxPower);
    j += ",\"avg_cadence_rpm\":" + jsonNum(avg(cadSum)) + ",\"max_cadence_rpm\":" + jsonNum(maxCad);
    j += ",\"avg_speed_kmh\":" + jsonNum(avg(speedSum), 1) + ",\"max_speed_kmh\":" + jsonNum(maxSpeed, 1);
    j += ",\"avg_resistance\":" + jsonNum(avg(resSum), 1) + ",\"max_resistance\":" + std::to_string(maxRes);
    j += ",\"total_s\":" + jsonNum(r.totalS) + "}";
    bool ele = std::any_of(r.rows.begin(), r.rows.end(), [](const RideFile::Row& x) { return x.hasEle; });
    j += ",\"samples\":{\"fields\":[\"t\",\"phase\",\"cadence_rpm\",\"speed_kmh\",\"power_w\",\"resistance\",\"hr\",\"distance_m\"";
    j += ele ? ",\"elevation_m\"]" : "]";
    j += ",\"phases\":[\"warmup\",\"main\",\"cooldown\"],\"rows\":[";
    for (size_t i = 0; i < r.rows.size(); i++) {
        const auto& x = r.rows[i];
        j += i ? ",[" : "[";
        j += std::to_string(x.t) + "," + std::to_string(x.phase) + "," + jsonNum(x.cadence) + "," + jsonNum(x.speed, 1) + "," +
             jsonNum(x.power) + "," + std::to_string(x.resistance) + "," + std::to_string(x.hr) + "," + jsonNum(x.distM, 1);
        if (ele) j += "," + (x.hasEle ? jsonNum(x.ele, 1) : string("null"));
        j += "]";
    }
    j += "]}}";
    return j;
}

string stampDeviceTime(const string& record, long long nowMs) {
    size_t end = record.find_last_of('}');
    if (end == string::npos) return record;
    return record.substr(0, end) + ",\"device_time_ms\":" + std::to_string(nowMs) + record.substr(end);
}

string recordId(const string& record) {
    // Our records start with "format", then "id", so a short look at the start is enough.
    size_t p = record.find("\"id\":\"");
    if (p == string::npos || p > 64) return "";
    p += 6;
    size_t e = record.find('"', p);
    return e == string::npos ? "" : record.substr(p, e - p);
}

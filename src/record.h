// Saved rides as Pulse Hub workout records (pulse.workout/1). No Windows calls, so selftest.cpp can check it.
// The format is described in pulse-home, architecture/workout-record.md. Text is UTF-8.
#pragma once
#include <string>
#include <vector>

// One ride as saved in its CSV (store.cpp writes it): the summary lines, then a row per second of moving time.
struct RideFile {
    int year = 0, month = 0, day = 0, hour = 0, minute = 0, second = 0;  // start, local time
    std::string mode;     // "Free ride", "Preset" or "Route"
    std::string program;  // a preset's name, or a route's
    double lengthMin = 0, routeKm = 0, totalS = 0;
    bool early = false, simulated = false;
    struct Row {
        int t = 0, phase = 0;  // phase: 0 warm-up, 1 main, 2 cool-down
        double cadence = 0, speed = 0, power = 0;
        int resistance = 0, hr = 0;  // hr 0 = no reading
        double distM = 0;            // from the start of the ride
        bool hasEle = false;
        double ele = 0;
    };
    std::vector<Row> rows;
};

// False if it isn't one of our ride files.
bool parseRideCsv(const std::string& text, RideFile* r);

struct RecordInfo {
    std::string device, appVersion;
    std::string personId, personName;  // a hub person; empty id = none
    int age = 0;                       // 0 = unknown: no zones
    double weightKg = 0;               // 0 = unknown: no calories
    long long startedMs = 0;           // the start, as ms since 1970 (UTC)
};

// "ride-<device>-<start ms>": the same ride always gets the same id, so sending it again is harmless.
std::string rideRecordId(const std::string& device, long long startedMs);
// The record, without device_time_ms: stampDeviceTime adds it when sending. Totals cover the main part only;
// the samples cover the whole ride, each marked with its phase.
std::string buildRideRecord(const RideFile& r, const RecordInfo& info);
// Adds "device_time_ms" (the device's clock now) as the record's last field, for the hub's clock correction.
std::string stampDeviceTime(const std::string& record, long long nowMs);
// The "id" of a record built by buildRideRecord, or empty.
std::string recordId(const std::string& record);
// A device name for records and topics: lower case letters, digits, - and _; "bike" if nothing is left.
std::string cleanDeviceName(const std::string& s);

// Self-checks for workout.h and store.cpp. build.cmd runs this after every build.
#include "workout.h"
#include "bike.h"
#include "route.h"
#include "store.h"
#include "update.h"
#include "json.h"
#include "record.h"
#include <stdio.h>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <exception>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
static bool approx(double a, double b) { return std::fabs(a - b) < 1e-4; }
static void run(Workout& w, double secs, double cadence, double power, int hr = 0) {
    for (int i = 0; i < (int)(secs * 4 + 0.5); i++) w.tick(0.25, cadence, power, 0, hr);
}

static LONG WINAPI onCrash(EXCEPTION_POINTERS* e) {
    printf("crashed: exception 0x%08lx\n", (unsigned long)e->ExceptionRecord->ExceptionCode);
    return EXCEPTION_EXECUTE_HANDLER;
}

int main() {
    setvbuf(stdout, nullptr, _IONBF, 0);  // nothing lost if a check crashes
    SetUnhandledExceptionFilter(onCrash);
    std::set_terminate([] { printf("crashed: an uncaught C++ exception\n"); abort(); });
    {   // heart-rate packets: 8-bit, 16-bit (flag bit 0), too short
        const unsigned char a[] = { 0x00, 72 }, b[] = { 0x01, 0x2C, 0x01 }, c[] = { 0x16, 150, 0x10, 0x03 };
        CHECK(parseHeartRate(a, 2) == 72 && parseHeartRate(b, 3) == 300 && parseHeartRate(c, 4) == 150);
        CHECK(parseHeartRate(a, 1) == 0 && parseHeartRate(b, 2) == 0);
    }
    // Zones for age 38 (max 182): 50% = 91, 90% = 163.8
    CHECK(hrZone(90, 38) == 0 && hrZone(91, 38) == 1 && hrZone(127, 38) == 2 && hrZone(128, 38) == 3);
    CHECK(hrZone(163, 38) == 4 && hrZone(164, 38) == 5 && hrZone(150, 0) == 0 && hrZone(0, 38) == 0);
    CHECK(approx(kcalPerMin(150, 75), 10.875));  // the spec's example
    {   // preset programs
        using P = Program;
        CHECK(programLevel(P::Hills, 0, 30) == 6 && programLevel(P::Hills, 299, 30) == 14 && programLevel(P::Hills, 300, 30) == 16);
        CHECK(programLevel(P::Hills, 600, 30) == 6 && programLevel(P::Hills, 1799, 30) == 8);  // repeats every 10 min
        CHECK(programLevel(P::Intervals, 119, 20) == 6 && programLevel(P::Intervals, 120, 20) == 18 && programLevel(P::Intervals, 180, 20) == 6);
        // Pyramid: 15 equal steps, 6 up to 20 and back; 2 min each at 30 min, 80 s at 20 min
        CHECK(programLevel(P::Pyramid, 119, 30) == 6 && programLevel(P::Pyramid, 120, 30) == 8 && programLevel(P::Pyramid, 840, 30) == 20);
        CHECK(programLevel(P::Pyramid, 960, 30) == 18 && programLevel(P::Pyramid, 1799, 30) == 6 && programLevel(P::Pyramid, 1800, 30) == 6);
        CHECK(programLevel(P::Pyramid, 79, 20) == 6 && programLevel(P::Pyramid, 80, 20) == 8);
        CHECK(approx(nextChange(P::Hills, 41, 30), 19) && approx(nextChange(P::Intervals, 10, 20), 110));
        CHECK(approx(nextChange(P::Intervals, 1150, 20), 50));  // no change left: counts down to the end
    }
    {   // heart-rate steering: one level per 30 s toward the zone, prompts, lost monitor
        HrSteer s;
        for (int i = 0; i < 4 * 30 - 1; i++) s.tick(0.25, 100, 109, 127, 80);
        CHECK(s.level == HrSteer::kStart && s.prompt == HrSteer::NONE);
        s.tick(0.25, 100, 109, 127, 80);
        CHECK(s.level == HrSteer::kStart + 1);
        s.tick(0.25, 100, 109, 127, 55);
        CHECK(s.prompt == HrSteer::PEDAL_FASTER);  // below target and cadence under 60
        for (int i = 0; i < 4 * 60 * 10; i++) s.tick(0.25, 100, 109, 127, 80);
        CHECK(s.level == HrSteer::kMax && s.prompt == HrSteer::PEDAL_FASTER);  // stuck at 24 for 2 min
        s.tick(0.25, 115, 109, 127, 80);
        CHECK(s.prompt == HrSteer::NONE);
        int before = s.level;
        for (int i = 0; i < 4 * 120; i++) s.tick(0.25, 0, 109, 127, 80);
        CHECK(s.level == before && s.prompt == HrSteer::LOST);
        for (int i = 0; i < 4 * 60 * 15; i++) s.tick(0.25, 150, 109, 127, 80);
        CHECK(s.level == 1 && s.prompt == HrSteer::EASE_OFF);
    }
    {   // GPX: name with an entity, either quote style, attributes on a new line; 0.001 deg of latitude = 111.195 m
        const char* gpx = "<?xml version=\"1.0\"?><gpx><metadata><name>Hill &amp; Dale</name></metadata><trk><trkseg>"
                          "<trkpt lat=\"0\" lon=\"0\"><ele>100</ele></trkpt>"
                          "<trkpt lat='0.001' lon='0'><ele>105</ele></trkpt>"
                          "<trkpt\n lat=\"0.002\" lon=\"0\"><ele>103</ele></trkpt></trkseg></trk></gpx>";
        Route r;
        CHECK(parseGpx(gpx, r) && r.hasEle && r.name == L"Hill & Dale" && r.dist.size() == 3);
        CHECK(std::fabs(r.length() - 222.39) < 0.05 && approx(r.gain, 5));
        CHECK(std::fabs(r.eleAt(r.dist[1] / 2) - 102.5) < 1e-6 && approx(r.eleAt(-5), 100) && approx(r.eleAt(1e6), 103));
        CHECK(std::fabs(r.gradeAt(0) - 5 / r.dist[1]) < 1e-6);  // over the next 50 m
        CHECK(r.gradeAt(r.length()) == 0);
        Route n;  // a point without elevation: listed, but greyed out
        CHECK(parseGpx("<trkpt lat=\"0\" lon=\"0\"/><rtept lat=\"0.001\" lon=\"0\"><ele>5</ele></rtept>", n) && !n.hasEle);
        CHECK(!parseGpx("<trkpt lat=\"0\" lon=\"0\"><ele>1</ele></trkpt>", n));  // one point is not a route
        CHECK(parseGpx("<rtept lat=\"0\" lon=\"0\"><ele>1</ele></rtept><trkpt lat=\"0.001\" lon=\"0\"/>"
                       "<rtept lat=\"0.002\" lon=\"0\"><ele>3</ele></rtept>", n) && n.dist.size() == 3 && !n.hasEle && n.ele[2] == 3);
        std::string big;  // a 2 MB track: was quadratic, about 5 s here and minutes on the tablet
        for (int i = 0; i < 20000; i++)
            big += "<trkpt lat=\"" + std::to_string(i * 1e-4) + "\" lon=\"0\"><ele>100</ele><time>2026-01-01T00:00:00Z</time></trkpt>\n";
        ULONGLONG t0 = GetTickCount64();
        CHECK(parseGpx(big, n) && n.dist.size() == 20000 && n.hasEle && GetTickCount64() - t0 < 1000);
        // Resistance for a 75 kg rider at 80 rpm (30 km/h): flat 174 W -> 18; 3% 382 W -> 25; downhill and standing still -> 1
        CHECK(routeLevel(0, 80, 75) == 18 && routeLevel(0.03, 80, 75) == 25 && routeLevel(0.2, 80, 75) == 32);
        CHECK(routeLevel(-0.05, 80, 75) == 1 && routeLevel(0.05, 0, 75) == 1);
        Workout w;  // the main part ends at the route's end: 99 m at 8.33 m/s
        w.routeLength = 99;
        w.skip();
        run(w, 11.75, 80, 100);
        CHECK(w.phase == Phase::Main && w.endedEarly());
        run(w, 0.25, 80, 100);
        CHECK(w.phase == Phase::Cooldown && !w.endedEarly());
    }
    {   // a preset's main part ends by itself at its length
        Workout w;
        w.mainLength = 1200;
        w.skip();
        run(w, 1199.75, 80, 100);
        CHECK(w.phase == Phase::Main);
        run(w, 0.25, 80, 100);
        CHECK(w.phase == Phase::Cooldown && !w.endedEarly());
        Workout e;
        e.mainLength = 1200;
        e.skip();
        run(e, 60, 80, 100);
        e.end();
        CHECK(e.phase == Phase::Cooldown && e.endedEarly());
        Workout f;  // free ride: never early
        f.skip();
        f.end();
        CHECK(!f.endedEarly());
    }
    {   // calories need a weight, zones need an age, pauses count for neither
        Workout w;
        w.skip();
        run(w, 60, 80, 150, 130);
        CHECK(approx(w.kcal, 0) && approx(w.zoneSecs[3], 0) && approx(w.avgHr(), 130));
        Workout v;
        v.weightKg = 75;
        v.age = 38;
        v.skip();
        run(v, 60, 80, 150, 130);  // zone 3
        run(v, 30, 80, 150, 0);    // monitor lost
        run(v, 10, 0, 0, 170);     // counts until the auto-pause tick at 3 s, so 2.75 s
        CHECK(approx(v.kcal, 10.875 * 1.5 + kcalPerMin(0, 75) * 2.75 / 60));
        CHECK(approx(v.zoneSecs[3], 60) && approx(v.zoneSecs[5], 2.75) && approx(v.hrSecs, 62.75) && v.maxHr == 170);
        CHECK(v.samples[59].hr == 130 && v.samples[60].hr == 0);
    }
    // Power table, same results as the Dart code
    CHECK(bikePower(0, 10) == 0);
    CHECK(approx(bikePower(80, 10), 85.0));
    CHECK(approx(bikePower(85, 10), 85.0 + (98.2 - 85.0) / 10 * 5));
    CHECK(approx(bikePower(105, 10), 1.05 * 123.5));
    CHECK(approx(bikePower(50, 40), 242.0));  // resistance clamps to 32
    CHECK(approx(bikeSpeedKmh(80), 30.0));

    {   // warm-up lasts 60 s of pedalling, then main starts
        Workout w;
        run(w, 59.75, 80, 100);
        CHECK(w.phase == Phase::Warmup);
        run(w, 0.25, 80, 100);
        CHECK(w.phase == Phase::Main);
    }
    {   // auto-pause, manual pause, end -> cool-down -> finish
        Workout w;
        w.skip();
        CHECK(w.phase == Phase::Main);
        run(w, 10, 80, 100);
        CHECK(approx(w.mainMoving, 10) && w.samples.size() == 10 && w.samples[9].phase == Phase::Main);
        CHECK(approx(w.distanceM, 30 / 3.6 * 10));
        run(w, 2.75, 0, 0);
        CHECK(!w.paused());
        run(w, 0.25, 0, 0);
        CHECK(w.paused());
        double m = w.moving;
        run(w, 5, 0, 0);
        CHECK(approx(w.moving, m));
        run(w, 1, 80, 100);
        CHECK(!w.paused() && approx(w.moving, m + 1));
        w.togglePause();
        run(w, 5, 80, 100);
        CHECK(w.paused() && approx(w.moving, m + 1));
        w.togglePause();
        CHECK(!w.paused());
        w.end();
        CHECK(w.phase == Phase::Cooldown);
        w.skip();
        CHECK(w.phase == Phase::Done);
    }
    {   // a ride left paused lets the heart-rate monitor go, and pedalling brings it back
        Workout w;
        run(w, 10, 80, 100);
        run(w, 100, 0, 0);
        CHECK(!w.left());
        run(w, 30, 0, 0);
        CHECK(w.left());
        run(w, 1, 80, 100);
        CHECK(!w.left());
    }
    {   // Resume during auto-pause doesn't stick a manual pause on
        Workout w;
        w.skip();
        run(w, 4, 0, 0);
        CHECK(w.autoPause);
        w.togglePause();
        CHECK(!w.manualPause);
    }
    {   // End during warm-up finishes straight away
        Workout w;
        w.end();
        CHECK(w.phase == Phase::Done && w.endedInWarmup);
    }
    {   // cool-down ends by itself after 60 s
        Workout w;
        w.skip();
        w.end();
        run(w, 60, 80, 50);
        CHECK(w.phase == Phase::Done && !w.endedInWarmup);
    }
    {   // averages cover all moving time
        Workout w;
        w.skip();
        run(w, 10, 80, 100);
        run(w, 10, 60, 50);
        CHECK(approx(w.avgPower(), 75) && approx(w.avgCadence(), 70) && approx(w.maxPower, 100));
    }
    {   // saved only with kMinMainToSave of main-part pedalling; warm-up time doesn't count
        Workout w;
        run(w, 60, 80, 100);
        run(w, Workout::kMinMainToSave - 1, 80, 100);
        CHECK(!w.worthSaving());
        run(w, 1, 80, 100);
        CHECK(w.worthSaving());
        Workout e;
        e.end();
        CHECK(!e.worthSaving());
    }
    {   // profiles and workouts round-trip through files in a temp folder
        wchar_t tmp[MAX_PATH];
        GetTempPathW(MAX_PATH, tmp);
        std::wstring root = std::wstring(tmp) + L"ex5-selftest";
        std::filesystem::remove_all(root);
        storeInit(root);
        CHECK(loadProfiles().empty());
        int field;
        Profile p;
        p.name = L"Alex"; p.age = 38; p.weight = 75; p.email = L"a@b.c";
        CHECK(checkProfile(p, L"", {}, &field).empty() && field == -1);
        CHECK(saveProfile(p, L""));
        auto all = loadProfiles();
        CHECK(all.size() == 1 && all[0].name == L"Alex" && all[0].age == 38 && all[0].weight == 75 && all[0].email == L"a@b.c");
        Profile q = p;
        q.name = L"alex";
        CHECK(!checkProfile(q, L"", all, &field).empty() && field == 0);  // names are unique, ignoring case
        CHECK(checkProfile(q, L"Alex", all, &field).empty());             // but a profile can change its own case
        q.name = L"guest";
        CHECK(!checkProfile(q, L"", all, &field).empty() && field == 0);
        q.name = L"A/B";
        CHECK(!checkProfile(q, L"", all, &field).empty() && field == 0);
        q.name = L"Sam"; q.age = 9;
        CHECK(!checkProfile(q, L"", all, &field).empty() && field == 2);
        q.age = 0; q.weight = 201;
        CHECK(!checkProfile(q, L"", all, &field).empty() && field == 3);

        Workout w;
        w.weightKg = 75;
        w.age = 38;
        run(w, 60, 80, 100, 100);
        run(w, 300, 90, 150, 140);
        w.end();
        run(w, 60, 70, 60, 120);
        SYSTEMTIME s = { 2026, 11, 0, 28, 18, 30, 5, 0 };
        CHECK(saveWorkout(L"Alex", s, L"Free ride", L"", w));
        CHECK(!saveWorkout(L"Alex", s, L"Free ride", L"", w));  // never overwrites
        Workout bare;  // no weight, age or monitor; a 20-minute preset ended after 5
        bare.mainLength = 1200;
        bare.skip();
        run(bare, 300, 80, 100);
        s.wHour = 7;
        CHECK(saveWorkout(L"Alex", s, L"Preset", L"Hills", bare));
        auto list = listWorkouts(L"Alex");
        CHECK(list.size() == 2 && list[0].start.wHour == 18 && list[1].start.wHour == 7);  // newest first
        CHECK(list[0].mode == L"Free ride" && list[0].start.wDayOfWeek == 6 && approx(list[0].moving, 420));
        CHECK(list[1].mode == L"Hills · 20 min");
        CHECK(std::fabs(list[0].distanceM - w.distanceM) < 1 && approx(list[0].avgPower, std::round(w.avgPower())));
        CHECK(approx(list[0].kcal, std::round(w.kcal)) && approx(list[0].avgHr, std::round(w.avgHr())) && list[0].maxHr == 140);
        CHECK(approx(list[0].zoneSecs[3], 300) && approx(list[0].zoneSecs[1], 60) && approx(list[0].zoneSecs[2], 60));
        CHECK(list[1].kcal == 0 && list[1].avgHr == 0 && list[1].zoneSecs[1] == 0);
        auto smp = loadSamples(list[0].file);
        CHECK(smp.size() == 420 && smp[0].phase == Phase::Warmup && smp[60].phase == Phase::Main && smp[419].phase == Phase::Cooldown);
        CHECK(approx(smp[100].power, 150) && smp[100].cadence == 90 && smp[100].hr == 140);
        CHECK(loadSamples(list[1].file)[0].hr == 0 && !loadSamples(list[1].file)[0].hasEle);

        Profile sam;  // a route workout keeps its name, elevation and grade
        sam.name = L"Sam";
        CHECK(saveProfile(sam, L""));
        Workout rw;
        rw.routeLength = 5000;
        rw.skip();
        run(rw, 120, 80, 100);
        for (auto& x : rw.samples) { x.hasEle = true; x.ele = 190.5f; x.grade = 0.032f; }
        CHECK(saveWorkout(L"Sam", s, L"Route", L"Hill, Dale", rw));
        auto rl = listWorkouts(L"Sam");
        CHECK(rl.size() == 1 && rl[0].mode == L"Hill, Dale");
        auto rs = loadSamples(rl[0].file);
        CHECK(rs.size() == 120 && rs[5].hasEle && approx(rs[5].ele, 190.5) && std::fabs(rs[5].grade - 0.032) < 1e-6);
        CHECK(deleteProfile(L"Sam"));

        p.name = L"Alexandra";  // rename keeps the workouts
        CHECK(saveProfile(p, L"Alex"));
        all = loadProfiles();
        CHECK(all.size() == 1 && all[0].name == L"Alexandra" && all[0].workouts == 2);
        CHECK(deleteProfile(L"Alexandra") && loadProfiles().empty());
        CHECK(!deleteProfile(L"") && !deleteProfile(L".."));

        // Order: oldest first, then by name (any case); no age goes last.
        const wchar_t* names[] = { L"bea", L"Cal", L"abe", L"Dan", L"Eve" };
        const int ages[] = { 0, 40, 40, 30, 0 };
        for (int i = 0; i < 5; i++) { Profile o; o.name = names[i]; o.age = ages[i]; CHECK(saveProfile(o, L"")); }
        all = loadProfiles();
        CHECK(all.size() == 5 && all[0].name == L"abe" && all[1].name == L"Cal" && all[2].name == L"Dan" &&
              all[3].name == L"bea" && all[4].name == L"Eve");
        std::filesystem::remove_all(root);
    }
    printf("checking the hub link\n");
    {   // JSON: the hub's list of people, ids as text or numbers, names per language, and broken replies refused
        JVal v;
        CHECK(parseJson("\xEF\xBB\xBF{\"profiles\": [{\"id\": \"7\", \"name\": \"Sam\", \"names\": {\"zh\": \"\\u5c71\\ud83d\\ude00\"}, "
                        "\"age\": 40, \"weight_kg\": 70.4, \"settings\": {\"bike\": [1, 2, {\"a\": null}]}, \"x\": true}, {\"id\": 9}], "
                        "\"server_time_ms\": 1.7e12}", v));
        const JVal& a = v["profiles"];
        CHECK(a.type == JVal::Arr && a.a.size() == 2 && a.at(0)["id"].text() == "7" && a.at(1)["id"].text() == "9");
        CHECK(a.at(0)["names"]["zh"].s == "\xE5\xB1\xB1\xF0\x9F\x98\x80" && approx(a.at(0)["weight_kg"].number(), 70.4));
        CHECK(a.at(0)["missing"].type == JVal::Null && a.at(1)["age"].number(-1) == -1 && approx(v["server_time_ms"].number(), 1.7e12));
        CHECK(!parseJson("{\"a\": 1,}", v) && !parseJson("[1 2]", v) && !parseJson("\"open", v) && !parseJson("{} x", v));
        CHECK(jsonQuote("a\"b\\c\n\x01") == "\"a\\\"b\\\\c\\n\\u0001\"");
        CHECK(jsonNum(12.0, 1) == "12" && jsonNum(0.25, 2) == "0.25" && jsonNum(-0.0001, 1) == "0" && jsonNum(1234.56, 1) == "1234.6");
        CHECK(cleanDeviceName("Garage Bike #2") == "garage-bike-2" && cleanDeviceName("!!") == "bike" && cleanDeviceName("bike") == "bike");
        CHECK(rideRecordId("bike", 1764504600000LL) == "ride-bike-1764504600000");
        std::string r = stampDeviceTime("{\"format\":\"pulse.workout/1\",\"id\":\"ride-bike-1\"}", 42);
        CHECK(r == "{\"format\":\"pulse.workout/1\",\"id\":\"ride-bike-1\",\"device_time_ms\":42}" && recordId(r) == "ride-bike-1");
    }
    printf("checking ride records\n");
    {   // a saved ride as a hub record: totals for the main part only, samples for all of it
        wchar_t tmp[MAX_PATH];
        GetTempPathW(MAX_PATH, tmp);
        std::wstring root = std::wstring(tmp) + L"pulseride-record-selftest";
        std::filesystem::remove_all(root);
        storeInit(root);
        Profile p;
        p.name = L"Sam";
        p.age = 40;
        p.weight = 70;
        CHECK(saveProfile(p, L""));
        Workout w;
        w.age = 40;
        w.weightKg = 70;
        w.mainLength = 120;
        run(w, 60, 80, 150, 120);  // warm-up
        run(w, 120, 80, 150, 150);  // main, ends by itself
        run(w, 20, 60, 50, 140);   // cool-down
        SYSTEMTIME t = { 2026, 11, 0, 30, 7, 10, 0, 0 };
        std::wstring file;
        CHECK(saveWorkout(L"Sam", t, L"Preset", L"Hills", w, true, &file) && !file.empty());
        std::ifstream f(std::filesystem::path(file), std::ios::binary);
        std::stringstream ss;
        ss << f.rdbuf();
        f.close();  // so the folder can be removed at the end
        RideFile ride;
        CHECK(parseRideCsv(ss.str(), &ride) && ride.year == 2026 && ride.minute == 10 && ride.mode == "Preset" && ride.program == "Hills");
        CHECK(ride.simulated && !ride.early && approx(ride.lengthMin, 2) && ride.rows.size() == 200);
        RecordInfo info;
        info.device = "bike";
        info.appVersion = "0.9.0";
        info.personId = "7";
        info.personName = "Sam";
        info.age = 40;
        info.weightKg = 70;
        info.startedMs = 1764504600000LL;
        JVal v;
        CHECK(parseJson(buildRideRecord(ride, info), v));
        CHECK(v["format"].s == "pulse.workout/1" && v["id"].s == "ride-bike-1764504600000" && v["activity"].s == "bike");
        CHECK(v["person"]["id"].s == "7" && v["simulated"].b && v["program"]["kind"].s == "plan" && v["program"]["name"].s == "Hills");
        CHECK(v["duration_s"].number() == 120 && v["moving_s"].number() == 120 && v["ended"].s == "complete");
        CHECK(std::fabs(v["distance_m"].number() - 120 * 30 / 3.6) < 1);  // 80 rpm = 30 km/h, main part only
        CHECK(std::fabs(v["calories_kcal"].number() - kcalPerMin(150, 70) * 2) < 0.1);
        CHECK(v["hr"]["avg"].number() == 150 && v["hr"]["max_hr"].number() == 180 && v["hr"]["zone_s"].a.size() == 6);
        CHECK(v["hr"]["zone_s"].at(4).number() == 120);  // 150 of 180 is 83%: zone 4, for the whole main part
        CHECK(v["bike"]["avg_power_w"].number() == 150 && v["samples"]["rows"].a.size() == 200);
        CHECK(v["samples"]["rows"].at(0).at(1).number() == 0 && v["samples"]["rows"].at(199).at(1).number() == 2);  // phases
        info.weightKg = 0;
        info.age = 0;
        CHECK(parseJson(buildRideRecord(ride, info), v) && v["calories_kcal"].type == JVal::Null && v["hr"]["zone_s"].type == JVal::Null);
        CHECK(!parseRideCsv("not,a ride\n", &ride));
        std::filesystem::remove_all(root);
    }
    printf("checking people from the hub\n");
    {   // people from the hub: link by name, add, update, rename, and keep the ones the hub drops
        wchar_t tmp[MAX_PATH];
        GetTempPathW(MAX_PATH, tmp);
        std::wstring root = std::wstring(tmp) + L"pulseride-hub-selftest";
        std::filesystem::remove_all(root);
        storeInit(root);
        Profile sam, alex;
        sam.name = L"sam";  // on the tablet before the hub: the same person as the hub's Sam
        sam.email = L"s@example.com";
        alex.name = L"Alex";
        CHECK(saveProfile(sam, L"") && saveProfile(alex, L""));
        Workout w;
        run(w, 200, 80, 150);
        SYSTEMTIME t = { 2026, 11, 0, 29, 7, 10, 0, 0 };
        CHECK(saveWorkout(L"sam", t, L"Free ride", L"", w));
        std::vector<HubPerson> hub = { { "7", L"Sam", 40, 70 }, { "9", L"Mei", 12, 40 }, { "11", L"Guest", 0, 0 } };
        CHECK(applyHubPeople(hub));
        auto all = loadProfiles();
        auto find = [&](const wchar_t* n) -> const Profile* {
            for (auto& p : all) if (p.name == n) return &p;
            return nullptr;
        };
        CHECK(all.size() == 4 && find(L"sam") && find(L"sam")->hubId == "7" && find(L"sam")->fromHub() && find(L"sam")->age == 40);
        CHECK(find(L"sam")->weight == 70 && find(L"sam")->email == L"s@example.com" && find(L"sam")->workouts == 1);
        CHECK(find(L"Mei") && find(L"Mei")->hubId == "9" && find(L"Mei")->age == 12 && find(L"Guest (hub)"));
        CHECK(find(L"Alex") && find(L"Alex")->hubId.empty() && !find(L"Alex")->fromHub());
        CHECK(!applyHubPeople(hub));  // nothing new
        hub = { { "7", L"Samuel", 41, 71 }, { "11", L"Guest", 0, 0 } };  // renamed on the hub; Mei removed from it
        CHECK(applyHubPeople(hub));
        all = loadProfiles();
        CHECK(find(L"Samuel") && find(L"Samuel")->hubId == "7" && find(L"Samuel")->age == 41 && find(L"Samuel")->workouts == 1);
        CHECK(!find(L"sam") && find(L"Mei") && find(L"Mei")->hubId == "9" && !find(L"Mei")->fromHub());
        hub = { { "7", L"Samuel", 41, 71 }, { "12", L"Alex", 30, 60 } };  // a new hub person named like someone here
        CHECK(applyHubPeople(hub));
        all = loadProfiles();
        CHECK(find(L"Alex") && find(L"Alex")->hubId == "12");  // linked, not doubled
        // someone here is a hub person under another name: their rides move, and none is overwritten
        Profile al;
        al.name = L"Al";
        al.email = L"al@example.com";
        CHECK(saveProfile(al, L"") && saveWorkout(L"Al", t, L"Free ride", L"", w));
        SYSTEMTIME t2 = t;
        t2.wDay = 30;
        CHECK(saveWorkout(L"Al", t2, L"Free ride", L"", w));
        all = loadProfiles();
        CHECK(linkProfile(*find(L"Samuel"), *find(L"Alex")) == -1 && linkProfile(*find(L"Al"), *find(L"Mei")) == -1);  // only from here to the hub's
        CHECK(linkProfile(*find(L"Al"), *find(L"Samuel")) == 2);  // Samuel has a ride in the same minute as the first
        all = loadProfiles();
        CHECK(!find(L"Al") && find(L"Samuel")->workouts == 3 && find(L"Samuel")->hubId == "7" && find(L"Samuel")->email == L"s@example.com");
        CHECK(listWorkouts(L"Samuel").size() == 3 && !std::filesystem::exists(root + L"\\Al"));
        CHECK(!applyHubPeople(hub));  // and the hub's next list doesn't bring them back
        CHECK(hubFolderName(L"A/B:C?", "5") == L"A_B_C_" && hubFolderName(L"  ", "5") == L"Person 5");
        CHECK(hubFolderName(L"guest", "5") == L"Guest (hub)" && hubFolderName(L"Name that is far too long for a tile", "5").size() == 24);
        std::filesystem::remove_all(root);
    }
    {   // auto-update: versions, and GitHub's releases/latest reply (pretty-printed, as the API sends it)
        CHECK(versionNumber("v1.2.3") == 1002003 && versionNumber("1.10.0") > versionNumber("1.9.9"));
        CHECK(versionNumber("v1.2") == -1 && versionNumber("v1.2.3-beta") == -1 && versionNumber("") == -1);
        const char* j = R"({
  "tag_name": "v1.1.0",
  "name": "Pulse Ride 1.1.0",
  "assets": [
    { "name": "notes.txt", "digest": "sha256:aaaa", "browser_download_url": "https://github.com/x/notes.txt" },
    {
      "name": "PulseRide-1.1.0.zip",
      "uploader": { "login": "someone" },
      "digest": "sha256:0123abcd",
      "browser_download_url": "https://github.com/jackxuhong/pulse-ride/releases/download/v1.1.0/PulseRide-1.1.0.zip"
    }
  ],
  "body": "Say \"name\": \"PulseRide-1.1.0.zip\" in the notes"
})";
        Release r;
        CHECK(parseRelease(j, &r) && r.version == "1.1.0" && r.sha256 == "0123abcd" &&
              r.url == "https://github.com/jackxuhong/pulse-ride/releases/download/v1.1.0/PulseRide-1.1.0.zip");
        std::string noDigest = j;
        noDigest.replace(noDigest.find("\"sha256:0123abcd\""), 17, "null");
        CHECK(!parseRelease(noDigest, &r));                                    // no checksum: don't install
        CHECK(!parseRelease(R"({"tag_name": "v1.2.0", "assets": []})", &r));  // a release without the zip
        CHECK(!parseRelease(R"({"message": "Not Found"})", &r));               // no release yet
    }
    printf(fails ? "%d self-check(s) failed\n" : "All self-checks passed\n", fails);
    return fails != 0;
}

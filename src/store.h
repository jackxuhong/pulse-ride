// Profiles and saved workouts, as plain files under Data\ (one folder per profile, one CSV per workout).
#pragma once
#include <windows.h>
#include <string>
#include <vector>
#include "workout.h"

struct Profile {
    std::wstring name;
    int age = 0, weight = 0;  // 0 = not set
    std::wstring email;
    int workouts = 0;  // saved workout count, filled by loadProfiles
    // A person from Pulse Hub: their hub id, and whether the hub's latest list still has them. Name, age and weight
    // then come from the hub. Without an id, the person is kept on this tablet only and never sent to the hub.
    std::string hubId;
    bool onHub = false;
    bool fromHub() const { return !hubId.empty() && onHub; }
};

// One person in the hub's list (GET /api/v1/profiles), as far as this app needs.
struct HubPerson {
    std::string id;
    std::wstring name;    // in English if the hub has a name per language
    int age = 0, weight = 0;  // 0 = not set; weight in whole kg
};

// Summary of one saved workout, read from the top of its CSV.
struct Saved {
    std::wstring file;  // full path
    SYSTEMTIME start = {};
    std::wstring mode;  // display title: "Free ride", or the program and length, e.g. "Hills · 30 min"
    double total = 0, moving = 0, distanceM = 0, avgSpeed = 0, maxSpeed = 0, avgPower = 0, maxPower = 0, avgCadence = 0;
    double kcal = 0, avgHr = 0, maxHr = 0, zoneSecs[6] = {};  // 0 = not recorded
};

void storeInit(const std::wstring& dataDir);
std::vector<Profile> loadProfiles();  // sorted by name
// Returns an error message and the field it's about (0 name, 1 email, 2 age, 3 weight), or empty if the profile
// can be saved. p.name must already be trimmed. oldName is empty for a new profile.
std::wstring checkProfile(const Profile& p, const std::wstring& oldName, const std::vector<Profile>& all, int* field);
bool saveProfile(const Profile& p, const std::wstring& oldName);  // renames the folder if the name changed
bool deleteProfile(const std::wstring& name);                     // and all its workouts
// Someone kept on this tablet is the hub person `to` under another name: moves their rides there and removes them here.
// Returns the number of rides moved, or -1 if something couldn't be moved; what's left stays, so it can be tried again.
int linkProfile(const Profile& from, Profile to);
// mode: "Free ride", "Preset" or "Route"; program: the preset's or route's name, or empty. simulated: ridden on the
// --sim bike, so never sent to the hub. *path, if given, gets the new file's full path.
bool saveWorkout(const std::wstring& profile, const SYSTEMTIME& start, const wchar_t* mode, const wchar_t* program, const Workout& w,
                 bool simulated = false, std::wstring* path = nullptr);
// Brings the people on this tablet in line with the hub's list: updates the ones linked to it, links a person kept on
// the tablet to the hub person with the same name, adds the rest, and marks those the hub no longer lists. Nobody is
// deleted, and no ride is touched. Returns true if anything changed.
bool applyHubPeople(const std::vector<HubPerson>& hub);
// The folder name for a hub person's name: what Windows allows, at most 24 characters, never "Guest".
std::wstring hubFolderName(const std::wstring& name, const std::string& id);
std::vector<Saved> listWorkouts(const std::wstring& profile);  // newest first
std::vector<Sample> loadSamples(const std::wstring& file);

// Pulse Hub over HTTP on the home network: people come from the hub, finished rides go to it from an outbox.
// The app always starts the connection; the hub never calls in. The rules are in pulse-home,
// architecture/device-integration.md and api.md.
//
// Files in Data\:
//   settings.txt   hub=<address> and device=<this bike's name>. Without a hub line, the built-in address is used;
//                  an empty one means no hub.
//   Outbox\        one <record id>.json per ride waiting for the hub, oldest sent first. The hub keys on the id, so
//                  sending one again after a lost reply does no harm. A ride the hub can't accept is renamed
//                  .refused and kept. sent.txt lists the ids the hub has, so earlier rides aren't queued twice.
#pragma once
#include <windows.h>
#include <string>
#include <vector>
#include "store.h"

#define PULSE_DEFAULT_HUB L"http://pulse-hub:8080"

enum class HubStatus { NotSet, NotTried, Ok, Unreachable };

struct HubSettings {
    std::wstring url;     // empty = no hub
    std::string device;   // lower case, e.g. "bike"
};

void hubInit(const std::wstring& dataDir);  // reads settings.txt; call after storeInit
HubSettings hubSettings();
bool hubSaveSettings(HubSettings s);  // cleans the device name, writes settings.txt and syncs soon

// Starts the background thread. Each good list of people arrives as `msg` posted to `notify`, with a
// std::vector<HubPerson>* in lParam that the receiver deletes; apply it with applyHubPeople from the UI thread.
void hubStart(HWND notify, UINT msg);
void hubPoke(bool profilesToo);  // sync now instead of at the next minute
bool hubBusy();                  // a sync asked for with hubPoke hasn't finished yet

HubStatus hubStatus();
std::wstring hubError();  // why it last couldn't reach the hub, in a few words
int hubWaiting();         // rides in the outbox
int hubRefused();         // rides the hub refused, kept in the outbox as .refused
int hubPeople();          // people in the last good list, -1 before one arrives

// Puts a saved ride (its CSV) of a hub person in the outbox. False for a simulated ride, someone not from the hub,
// or a file it can't read or write. Never sends anything itself.
bool hubQueueRide(const std::wstring& csvPath, const Profile& p);
// Puts every saved ride of the hub people in the outbox that the hub doesn't have and isn't waiting already.
// Returns how many were added.
int hubQueueEarlier(const std::vector<Profile>& profiles);

// One sync on this thread, for --hub-sync: the people (applied to Data\ at once) and then the outbox.
// Returns 0 when the hub was reached and the outbox is empty, 1 for no hub set, 2 when it couldn't reach the hub,
// 3 when rides are left in the outbox.
int hubSyncNow();

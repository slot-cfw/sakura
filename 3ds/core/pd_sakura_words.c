#include <string.h>

#include "pd_tr.h"

static const struct {
    const char *theirs, *ours;
} WORDS[] = {
    { "%d more bosses after this one.", "%d more after this." },
    { "A battle opens this tab by itself,", "" },
    { "AUTO REFILL: another Repel goes on (+%d steps)", "Used another REPEL. %d more steps." },
    { "At most 5 on the bar; the rest open from MORE.", "Pick up to 5. The rest go in MORE." },
    { "Close and open the game again to read it as that", "Restart the game to switch." },
    { "Couldn't back up the save, so nothing was moved.", "Couldn't back up your save, so nothing was moved." },
    { "Every boss is beaten.", "You beat them all." },
    { "Every gym leader and the League are beaten.", "You beat them all." },
    { "FLY, USE and the battle buttons come at the next start", "Restart the game for FLY and the battle buttons." },
    { "HERE and BOSS come straight from the game's own data.", "" },
    { "Its buildings included. A ball = done.", "" },
    { "Moving POKéMON isn't available for this game.", "You can't move POKéMON in this game yet." },
    { "Moving between box slots isn't available here.", "You can't move it there." },
    { "No evolution links found.", "Doesn't evolve." },
    { "No learnset data.", "No moves listed." },
    { "No matching entries.", "Nothing found." },
    { "No party member can use a Potion", "A Potion won't help anyone right now." },
    { "Not now: close the game's menus first", "Close the game's menu first." },
    { "Not now: move POKéMON on the field, out of battles and menus.", "Finish what you're doing in the game first." },
    { "Not now: only on the field.", "Finish what you're doing in the game first." },
    { "Nothing listed for this area.", "Nothing listed here." },
    { "Party full: swap %s with which POKéMON?", "Choose who to swap for %s." },
    { "Please remove the MAIL.", "It's holding MAIL. Take that first." },
    { "PokeDaisy doesn't know this build. Pick the game it's a version of: LIKELY marks the ones your party reads as.",
      "Pick the game it's based on." },
    { "Potion unavailable", "You can't use a Potion right now." },
    { "Put every companion setting back to how it started? Your saves and states aren't touched.",
      "All your settings go back to normal. Your saves are safe." },
    { "Read as %s for now: checked once you have a party", "This looks like %s so far." },
    { "Read as %s, a new version: party, bag and map", "This looks like a new version of %s." },
    { "Read as %s: FLY, USE and the battle buttons at the next start",
      "This looks like %s. Restart for FLY and the battle buttons." },
    { "Read as {0}. If that's not the game you're playing, pick it below.",
      "This looks like {0}. Pick another if it isn't." },
    { "SETTINGS has what was detected.", "You can still play it." },
    { "Shown over the overworld, off in menus and battles.", "Hides in menus and battles." },
    { "Some want something done first.", "Some won't show up until later." },
    { "Species details unavailable for this cartridge.", "No details for this one." },
    { "Stats unavailable for this cartridge.", "No stats for this one." },
    { "Swap %s with which POKéMON?", "Choose who to swap for %s." },
    { "Tabs that aren't on the tab bar are here. Pick the bar's tabs in TAB BAR.", "" },
    { "Take off from land", "You need solid ground to take off." },
    { "The POKéDEX shows once the game", "" },
    { "The bag is empty.", "Nothing in this pocket." },
    { "The bag is full.", "No room in your bag." },
    { "The bag shows once the game", "" },
    { "The boxes have changed. Try again.", "Something moved. Try again." },
    { "The boxes show once the game", "" },
    { "The game still plays on its own, without the companion.", "You can still play it." },
    { "The party changed.", "Something moved. Try again." },
    { "The party or box changed.", "Something moved. Try again." },
    { "The region map's art wasn't found", "" },
    { "There's no guide for this game yet.", "" },
    { "This game's map isn't drawn", "" },
    { "This guide was written with the help of AI, from the game's own data. It can still get details wrong or leave things out: double-check anything that matters before relying on it.%s",
      "An AI helped write this guide, so it gets things wrong sometimes." },
    { "This version's POKéDEX tables", "" },
    { "Used! It lasts %d steps.", "It will last %d steps." },
    { "You can't use that now.", "This isn't the time to use that." },
    { "You haven't seen this POKéMON yet.", "You haven't met this one yet." },
    { "You've caught every POKéMON here.", "You've caught everything here." },
    { "Your party doesn't read as {0} - it does as {1}. Pick the game you're playing.", "This looks like {1}, not {0}." },
    { "Your party doesn't read as {0}: names and sprites may be wrong. Pick the game you're playing, or keep it.",
      "This doesn't look like {0}. Names and sprites could be wrong." },
    { "and its end takes you back.", "" },
    { "aren't in the 3DS companion yet.", "" },
    { "has loaded a save.", "" },
    { "here yet.", "" },
    { "in this ROM.", "" },
};

const char* sk_word(const char* text) {
    int low = 0, high = (int) (sizeof WORDS / sizeof *WORDS) - 1;
    while (low <= high) {
        const int mid = (low + high) / 2, d = strcmp(text, WORDS[mid].theirs);
        if (!d) return WORDS[mid].ours;
        if (d < 0) high = mid - 1;
        else low = mid + 1;
    }
    return text;
}

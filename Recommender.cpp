// ============================================================================
// Recommender.cpp: implementation of the autoplay engine
// Owner: Nicolas
// See Recommender.h for the overall idea (similarity graph, the 4 steps).
// ============================================================================
//
// HOW THIS FILE IS ORGANIZED
//   1. Private helpers: building the human-readable "reason" text, and
//      getting a song's neighbors sorted strongest-first
//   2. The played set: markPlayed / isPlayed / resetPlayed
//   3. pickNext(): the autoplay algorithm itself
// ============================================================================

#include "Recommender.h"

#include <algorithm>  // std::sort, std::find, std::remove_if
#include <cmath>      // std::isnan
#include <iomanip>    // std::setprecision
#include <queue>      // std::queue for the breadth-first search
#include <sstream>
#include <utility>    // std::pair

// ============================================================================
// 1. PRIVATE HELPERS (only visible inside this file)
// ============================================================================
namespace {

// Wraps text in double quotes: Blinding Lights -> "Blinding Lights"
std::string quoted(const std::string& s) {
    return "\"" + s + "\"";
}

// The title for an ID, or the ID itself if the song isn't in the catalog
// (the graph might mention an ID the catalog doesn't have).
std::string titleOf(const Catalog& catalog, const std::string& id) {
    const Song* song = catalog.findById(id);
    return song != nullptr ? song->title : id;
}

// Prints a score without pointless decimals: 7.0 -> "7", 4.25 -> "4.25".
// setprecision(4) means "at most 4 significant digits".
std::string formatScore(double score) {
    std::ostringstream os;
    os << std::setprecision(4) << score;  // 7 -> "7", 4.25 -> "4.25"
    return os.str();
}

// "1 hop" / "2 hops" (correct singular/plural).
std::string hopsText(int hops) {
    return std::to_string(hops) + (hops == 1 ? " hop" : " hops");
}

// join({"a", "b", "c"}, ", ") -> "a, b, c"
std::string join(const std::vector<std::string>& parts, const std::string& sep) {
    std::string out;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (i > 0) out += sep;  // separator goes BETWEEN items, not before the first
        out += parts[i];
    }
    return out;
}

// Explains WHY two songs are similar, for the reason text the user sees:
//   "same artist (The Weeknd), same genre (pop), shared tags: retro, synth"
// Returns "" if they have nothing in common that we can name (the graph's
// score might come from something else).
std::string sharedTraits(const Song& seed, const Song& pick) {
    std::vector<std::string> parts;
    if (loader::toLower(seed.artist) == loader::toLower(pick.artist)) {
        parts.push_back("same artist (" + pick.artist + ")");
    }
    if (seed.genre == pick.genre) {  // genres are already lowercase (Catalog cleans them)
        parts.push_back("same genre (" + pick.genre + ")");
    }
    // Tags in both songs, listed in the seed's order. Each song has only a
    // handful of tags, so a simple nested search (std::find) is plenty fast.
    std::vector<std::string> sharedTags;
    for (const std::string& tag : seed.tags) {
        if (std::find(pick.tags.begin(), pick.tags.end(), tag) != pick.tags.end()) {
            sharedTags.push_back(tag);
        }
    }
    if (!sharedTags.empty()) {
        parts.push_back("shared tags: " + join(sharedTags, ", "));
    }
    return join(parts, ", ");
}

// A song's neighbors, strongest edge first (equal scores: smaller ID first).
// The BFS uses this so that, among songs equally far away, it explores the
// most similar ones first, and so it always produces the same answer for the
// same graph.
// Edges with a NaN ("not a number") score are dropped first. NaN can't be
// compared meaningfully (every comparison with it is false), which would break
// std::sort's rules and could crash or scramble the sort.
std::vector<WeightedEdge> sortedNeighbors(const GraphView& graph, const std::string& id) {
    std::vector<WeightedEdge> edges = graph.neighborsOf(id);
    // "erase-remove idiom": remove_if moves the unwanted items to the end and
    // returns where they start; erase then chops them off.
    edges.erase(std::remove_if(edges.begin(), edges.end(),
                               [](const WeightedEdge& e) { return std::isnan(e.score); }),
                edges.end());
    std::sort(edges.begin(), edges.end(), [](const WeightedEdge& a, const WeightedEdge& b) {
        if (a.score != b.score) return a.score > b.score;  // higher score first
        return a.to < b.to;                                // tie: smaller ID first
    });
    return edges;
}

} // namespace

// ============================================================================
// 2. THE PLAYED SET
// ============================================================================

void Recommender::markPlayed(const std::string& songId) {
    if (!songId.empty()) playedIds_.insert(songId);  // inserting twice is harmless
}

bool Recommender::isPlayed(const std::string& songId) const {
    return playedIds_.count(songId) != 0;  // count() is 0 or 1 for a set
}

void Recommender::resetPlayed() {
    playedIds_.clear();
}

std::size_t Recommender::playedCount() const {
    return playedIds_.size();
}

// We loop over the CATALOG instead of comparing sizes
// (playedIds_.size() == catalog.size()), because playedIds_ could also hold
// IDs that aren't in the catalog, e.g. if the Player marked something odd.
bool Recommender::catalogHasUnplayed(const Catalog& catalog) const {
    for (const Song& song : catalog.songs()) {
        if (!isPlayed(song.id)) return true;  // stop at the first one found
    }
    return false;
}

// ============================================================================
// 3. pickNext(): THE AUTOPLAY ALGORITHM
// ============================================================================
//
// Structure of the function:
//   a. Empty catalog?  -> nothing to play.
//   b. Mark the seed as played (it just played).
//   c. If EVERYTHING has played, reset first (step 4). Doing the reset up
//      front guarantees steps 1-3 below always have an unplayed song to find.
//   d. Step 1 (greedy), step 2 (BFS), step 3 (catalog). The first step that
//      finds a song returns immediately.
//   e. Single-song catalog: replay that song.
Recommendation Recommender::pickNext(const std::string& seedSongId,
                                     const GraphView& graph,
                                     const Catalog& catalog) {
    Recommendation rec;  // starts as "not found"

    // a. Nothing to choose from.
    if (catalog.empty()) {
        rec.reason = "The catalog is empty, so there is nothing to play.";
        return rec;
    }

    // b. The seed is the song that just played, so it counts as played.
    //    findById returns nullptr for "" or an unknown ID; in that case there
    //    is no usable seed and steps 1-2 are skipped.
    const Song* seed = catalog.findById(seedSongId);
    if (seed != nullptr) markPlayed(seed->id);

    // c. Step 4, checked first: once everything has played, start a new
    //    cycle. The seed stays marked so it doesn't play twice in a row.
    if (!catalogHasUnplayed(catalog)) {
        resetPlayed();
        if (seed != nullptr) markPlayed(seed->id);
        rec.didReset = true;
    }
    const std::string prefix =
        rec.didReset ? "Every song has played, so starting a new cycle. " : "";

    // Every successful step ends the same way: fill in the answer, mark the
    // chosen song as played, and return. This lambda does that in one place.
    // [&] lets it read and change the local variables (rec, prefix) and call
    // markPlayed() on this Recommender.
    auto choose = [&](const std::string& id, PickSource source, int hops,
                      const std::string& why) {
        rec.found = true;
        rec.songId = id;
        rec.source = source;
        rec.hops = hops;
        rec.reason = prefix + why;
        markPlayed(id);
        return rec;
    };

    if (seed != nullptr) {
        // ---------------------------------------------------------------
        // STEP 1: GREEDY
        // One pass over the seed's neighbors, remembering the best
        // candidate so far (like finding the maximum of an array).
        // "Greedy" because it takes the best option right in front of it
        // without looking further ahead. O(number of neighbors).
        // ---------------------------------------------------------------
        const std::vector<WeightedEdge> neighbors = graph.neighborsOf(seed->id);
        const WeightedEdge* best = nullptr;  // nullptr = no candidate yet
        for (const WeightedEdge& edge : neighbors) {
            // Skip edges that can't be a valid pick:
            //   - a self-loop (the seed linked to itself)
            //   - a NaN score (can't be compared)
            //   - an ID the catalog doesn't have (stale graph data)
            //   - a song that already played this round
            if (edge.to == seed->id || std::isnan(edge.score) ||
                !catalog.containsId(edge.to) || isPlayed(edge.to)) {
                continue;
            }
            // Keep this edge if it beats the current best. On equal scores the
            // smaller ID wins, so the result doesn't depend on edge order.
            if (best == nullptr || edge.score > best->score ||
                (edge.score == best->score && edge.to < best->to)) {
                best = &edge;
            }
        }
        if (best != nullptr) {
            std::string why = "Similar to " + quoted(seed->title) +
                              " (score " + formatScore(best->score) + ")";
            const std::string traits = sharedTraits(*seed, *catalog.findById(best->to));
            if (!traits.empty()) why += ": " + traits;
            return choose(best->to, PickSource::DirectNeighbor, 1, why);
        }

        // ---------------------------------------------------------------
        // STEP 2: BREADTH-FIRST SEARCH (BFS)
        // Every neighbor has played, so look further out, in rings:
        //   ring 0: the seed
        //   ring 1: the seed's neighbors (all played, or step 1 would have
        //           picked one)
        //   ring 2: the neighbors' neighbors
        //   ...
        // A queue (first in, first out) makes the search finish a whole ring
        // before starting the next: songs in ring k are added to the back
        // of the queue while ring k-1 is still being taken from the front.
        // So the first unplayed song we come across is in the NEAREST
        // possible ring, i.e. the fewest links (hops) from the seed.
        //
        // `visited` remembers every song already put in the queue. Graphs
        // have cycles (A-B, B-C, C-A); without `visited` the search would go
        // round in circles forever. With it, each song is queued at most once,
        // so the search always ends.
        //
        // Each queue entry is (song ID, number of hops from the seed).
        // ---------------------------------------------------------------
        std::unordered_set<std::string> visited{seed->id};
        std::queue<std::pair<std::string, int>> frontier;  // (song ID, hops from seed)
        frontier.push({seed->id, 0});
        while (!frontier.empty()) {
            // Take the song at the front of the queue (copied, because
            // pop() destroys the queue's own copy).
            const auto [current, depth] = frontier.front();
            frontier.pop();
            for (const WeightedEdge& edge : sortedNeighbors(graph, current)) {
                // visited.insert(...).second is false if the song was already
                // in the set, i.e. already queued, so skip it.
                if (!visited.insert(edge.to).second) continue;  // already seen
                // A song is checked as soon as it's discovered: if it's a real
                // catalog song that hasn't played, it's our answer.
                if (catalog.containsId(edge.to) && !isPlayed(edge.to)) {
                    const std::string why =
                        "All neighbors of " + quoted(seed->title) +
                        " have played; closest unplayed song is " + hopsText(depth + 1) +
                        " away, via " + quoted(titleOf(catalog, current));
                    return choose(edge.to, PickSource::GraphSearch, depth + 1, why);
                }
                // Already played: still walk THROUGH it to reach songs beyond it.
                frontier.push({edge.to, depth + 1});
            }
        }
        // The queue emptied: every song reachable from the seed has played.
    }

    // -----------------------------------------------------------------------
    // STEP 3: CATALOG FALLBACK
    // Nothing unplayed is reachable through the graph (the seed has no edges,
    // the graph is split into separate pieces, or there's no usable seed).
    // Take the first unplayed song in catalog order. Next time, that song
    // becomes the seed, so autoplay continues through ITS part of the graph.
    // -----------------------------------------------------------------------
    for (const Song& song : catalog.songs()) {
        if (isPlayed(song.id)) continue;
        // Pick the explanation that matches the situation.
        std::string why;
        if (seed != nullptr) {
            why = "No unplayed songs are connected to " + quoted(seed->title) +
                  " in the similarity graph; next unplayed song in the catalog";
        } else if (seedSongId.empty()) {
            why = "No previous song to follow; next unplayed song in the catalog";
        } else {
            why = "Seed song '" + seedSongId +
                  "' is not in the catalog; next unplayed song in the catalog";
        }
        return choose(song.id, PickSource::CatalogFallback, 0, why);
    }

    // -----------------------------------------------------------------------
    // SINGLE-SONG CATALOG
    // We only get here if every song is played even after the reset in (c).
    // The reset left only the seed marked, so the seed must be the ONLY song
    // in the catalog: replaying it is the only option.
    // -----------------------------------------------------------------------
    if (seed == nullptr) {
        rec.reason = "No song available to play.";  // defensive; not expected
        return rec;
    }
    return choose(seed->id, PickSource::Replay, 0,
                  "Only one song in the catalog, so replaying " + quoted(seed->title));
}

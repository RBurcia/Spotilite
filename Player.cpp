// ============================================================================
// Player.cpp: play, queue, play next (with autoplay) and previous
// Owner: Roberto
// See Player.h for how the queue and the history stack are used.
// ============================================================================

#include "Player.h"

#include "Loader.h"           // Catalog
#include "Recommender.h"      // Recommender, GraphAdapter
#include "SimilarityGraph.h"  // SimilarityGraph

Player::Player(const Catalog& catalog, const SimilarityGraph& graph, Recommender& recommender)
    : catalog_(catalog), graph_(graph), recommender_(recommender) {}

void Player::startPlaying(const std::string& songId) {
    history_.push(songId);              // the top of the history is now this song
    recommender_.markPlayed(songId);    // autoplay won't pick it again this round
}

PlayResult Player::play(const std::string& songId) {
    PlayResult result;
    const Song* song = catalog_.findById(songId);
    if (song == nullptr) {
        result.message = "No song with ID \"" + songId + "\".";
        return result;
    }
    startPlaying(song->id);
    result.ok = true;
    result.song = song;
    result.source = PlaySource::User;
    return result;
}

bool Player::enqueue(const std::string& songId) {
    if (!catalog_.containsId(songId)) return false;
    queue_.push(songId);
    return true;
}

PlayResult Player::playNext() {
    PlayResult result;

    // 1. The queue comes first. Skip any ID that has disappeared from the
    //    catalog (e.g. after a reload) instead of failing.
    while (!queue_.empty()) {
        const std::string id = queue_.front();
        queue_.pop();
        if (const Song* song = catalog_.findById(id)) {
            startPlaying(song->id);
            result.ok = true;
            result.song = song;
            result.source = PlaySource::Queue;
            return result;
        }
    }

    // 2. Queue empty: autoplay from the song playing now ("" if none yet).
    const std::string seed = history_.empty() ? "" : history_.top();
    const GraphAdapter<SimilarityGraph> graphView(graph_);
    const Recommendation next = recommender_.pickNext(seed, graphView, catalog_);
    result.message = next.reason;
    if (!next.found) return result;  // only when the catalog is empty

    const Song* song = catalog_.findById(next.songId);  // found => it's in the catalog
    if (song == nullptr) return result;                  // defensive; not expected
    startPlaying(song->id);  // pickNext already marked it; marking again is harmless
    result.ok = true;
    result.song = song;
    result.source = PlaySource::Autoplay;
    return result;
}

PlayResult Player::previous() {
    PlayResult result;
    if (history_.size() < 2) {
        result.message = history_.empty() ? "Nothing has played yet."
                                          : "There is no song before this one.";
        return result;
    }
    history_.pop();  // drop the current song; the one before it is now on top
    const Song* song = catalog_.findById(history_.top());
    if (song == nullptr) {
        result.message = "The previous song is no longer in the catalog.";
        return result;
    }
    result.ok = true;
    result.song = song;
    result.source = PlaySource::Previous;
    return result;
}

const Song* Player::current() const {
    return history_.empty() ? nullptr : catalog_.findById(history_.top());
}

std::string Player::peekQueue() const {
    return queue_.empty() ? "" : queue_.front();
}

std::size_t Player::queueSize() const {
    return queue_.size();
}

std::size_t Player::historySize() const {
    return history_.size();
}

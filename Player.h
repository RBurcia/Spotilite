// ============================================================================
// Player.h: what is playing now, what plays next, and what played before
// Owner: Roberto
// ============================================================================
//
// WHAT THIS FILE IS
//   The Player keeps two lists of song IDs:
//
//   queue_    std::queue<std::string>   (first in, first out)
//             songs the user asked to hear next, in the order they were added
//             front -> [S010][S022][S004] <- back
//
//   history_  std::stack<std::string>   (last in, first out)
//             every song that has played; the TOP is the song playing now
//             top -> [S004]   <- now playing
//                    [S002]   <- "previous" goes back to this one
//                    [S001]
//
//   "Play next" takes the front of the queue. When the queue is empty it asks
//   the Recommender (autoplay) for the song most similar to the top of the
//   history stack, and passes on the reason it gives.
//
// The Player doesn't print anything. Each action returns a PlayResult, and
// main.cpp decides what to show. That keeps the Player easy to test.
//
// COST
//   play / enqueue / previous / queue and history sizes   O(1)
//   playNext from the queue                                O(1) average
//   playNext via autoplay                                  Recommender::pickNext
// ============================================================================

#ifndef SPOTILITE_PLAYER_H
#define SPOTILITE_PLAYER_H

#include "Song.h"

#include <cstddef>  // std::size_t
#include <queue>    // std::queue: the play queue
#include <stack>    // std::stack: the history
#include <string>

class Catalog;
class Recommender;
class SimilarityGraph;

// Where a song that started playing came from.
enum class PlaySource {
    None,      // nothing played (see PlayResult::message)
    User,      // picked by the user (menu 3)
    Queue,     // taken from the front of the queue
    Autoplay,  // chosen by the Recommender
    Previous   // went back with "previous"
};

// What happened after a Player action. Check `ok` first.
struct PlayResult {
    bool ok = false;               // true if a song is now playing because of this action
    const Song* song = nullptr;    // that song (points into the Catalog); nullptr if !ok
    PlaySource source = PlaySource::None;
    std::string message;           // why it failed, or the autoplay reason
};

class Player {
public:
    // The Player reads songs from `catalog`, builds autoplay picks from
    // `graph`, and records plays in `recommender`. All three are kept by
    // reference, so they must outlive the Player (main.cpp owns them).
    Player(const Catalog& catalog, const SimilarityGraph& graph, Recommender& recommender);

    // Starts playing a song right away (the queue is left alone).
    // Pushes it onto the history and marks it played for autoplay.
    // Fails only if the ID isn't in the catalog.
    PlayResult play(const std::string& songId);

    // Adds a song to the back of the queue.
    // Returns false (and changes nothing) if the ID isn't in the catalog.
    bool enqueue(const std::string& songId);

    // Plays the front of the queue; if the queue is empty, autoplay picks the
    // next song (message = the Recommender's reason). Queued IDs that are no
    // longer in the catalog are skipped. Fails only if the catalog is empty.
    PlayResult playNext();

    // Goes back to the song that played before the current one by popping
    // the current song off the history stack. Fails if fewer than two songs
    // have played.
    PlayResult previous();

    // The song playing now (top of the history), or nullptr if nothing has
    // played yet.
    const Song* current() const;

    // The ID at the front of the queue, or "" if the queue is empty.
    std::string peekQueue() const;

    std::size_t queueSize() const;
    std::size_t historySize() const;

private:
    // Pushes songId onto the history and marks it played. Shared by every way
    // a song can start playing, so none of them can forget to do either step.
    void startPlaying(const std::string& songId);

    const Catalog& catalog_;
    const SimilarityGraph& graph_;
    Recommender& recommender_;

    std::queue<std::string> queue_;    // songs to play next (front = next)
    std::stack<std::string> history_;  // songs that have played (top = now playing)
};

#endif // SPOTILITE_PLAYER_H

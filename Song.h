// ============================================================================
// Song.h: the shared "song record" used by every part of Spotilite
// ============================================================================
//
// WHAT THIS FILE IS
//   One struct, Song, that describes a single track: who made it, what it
//   sounds like (genre, tags, tempo), and a unique ID. It's the common format
//   the modules use to pass songs to each other:
//
//     data/songs.csv --(Catalog loads)--> Song --> Catalog (browse, lookup, add)
//                                              --> FavoritesBST (favorites list)
//                                              --> Recommender (autoplay reasons)
//                                              --> Player / SimilarityGraph (Roberto)
//
// WHERE THE VALUES COME FROM
//   Each row of data/songs.csv becomes one Song. The CSV columns map 1:1 onto
//   the fields below, in the same order:
//
//     id,title,artist,album,genre,tags,year,bpm
//     S001,Blinding Lights,The Weeknd,After Hours,pop,upbeat;retro;driving,2019,171
//
// WHY A PLAIN STRUCT (NOT A CLASS WITH METHODS)
//   A Song is just data: it has no behavior and no rules of its own to protect.
//   The Catalog checks and cleans the values (trims spaces, lowercases genre
//   and tags, checks year/bpm ranges) before a Song is stored, so code that
//   receives a Song from the Catalog can trust it.
//
// FROZEN
//   Both partners' code depends on this layout. Don't add, rename or reorder
//   fields without telling the other person, and update data/songs.csv and
//   the CSV parser in Loader.cpp at the same time.
// ============================================================================

#ifndef SPOTILITE_SONG_H  // include guard: stops this file from being
#define SPOTILITE_SONG_H  // processed twice when several headers include it

#include <string>
#include <vector>

// One track. A default-constructed Song is blank (empty strings, year and
// bpm 0). Songs you get from the Catalog (findById, findByTitle, browse,
// addSong) are always cleaned and valid.
struct Song {
    // Unique ID such as "S001". The Catalog uses it as the hash map key, and
    // it's how other modules refer to a song (history stack, graph nodes,
    // the Recommender's "played" set). New songs get the next number
    // (S051, S052, ...) from Catalog::addSong().
    std::string id;

    // Display title, original capitalization kept ("bad guy", "HUMBLE.").
    // Titles are unique ignoring case, so the user can pick a song by title.
    std::string title;

    std::string artist;  // e.g. "The Weeknd", "Mark Ronson feat. Bruno Mars"
    std::string album;   // may be empty for singles added by the user

    // Genre in lowercase ("pop", "hip-hop", "r&b"), so "Pop" and "pop" compare
    // equal when the similarity graph or Recommender checks "same genre".
    std::string genre;

    // Descriptive keywords ("upbeat", "retro", "driving"). They're lowercase,
    // trimmed, with no duplicates, kept in the order they were written.
    // Shared tags are what link two songs in the similarity graph, which is why
    // every song in data/songs.csv has at least 3.
    std::vector<std::string> tags;

    int year = 0;  // release year, 1900-2100 (checked by the Catalog)
    int bpm = 0;   // tempo in beats per minute, 1-400 (checked by the Catalog)
};

#endif // SPOTILITE_SONG_H

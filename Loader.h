// ============================================================================
// Loader.h: the song Catalog (loading, lookup, browsing, adding songs)
// Owner: Nicolas
// ============================================================================
//
// WHAT THIS FILE IS
//   The Catalog is Spotilite's library: every song the player knows about.
//   It is created once at startup from data/songs.csv. After that, the rest
//   of the program asks it questions:
//     "which song has ID S007?"           -> findById()
//     "which song is called 'bad guy'?"   -> findByTitle()
//     "list everything A-Z"               -> titleAZ() / browse()
//     "add this new song"                 -> addSong()
//
// HOW THE SONGS ARE STORED: three structures, each with its own job
//
//   songs_      std::vector<Song>, in the order songs were added
//               [S001 Blinding Lights][S002 Save Your Tears] ... [S050 Three Little Birds]
//               -> keeps the "oldest added / newest added" order for browsing
//
//   byId_       std::unordered_map<std::string, Song>   (hash map: ID -> song)
//               "S001" -> {Blinding Lights, The Weeknd, ...}
//               -> answers "find song by ID" in O(1) average time, instead of
//                  scanning all n songs
//
//   titleToId_  std::unordered_map<std::string, std::string>  (hash map: title -> ID)
//               "blinding lights" -> "S001"
//               -> answers "find song by title" in O(1) average time. The key
//                  is the *normalized* title (lowercase, extra spaces removed)
//                  so "  BLINDING   lights " finds the same song. It stores
//                  the ID rather than a third copy of the Song; the ID then
//                  leads to the song through byId_.
//
//   All three always describe the same set of songs: songs only get in through
//   one private function, Catalog::insert(), which updates all three together.
//
// LOADING AND ERRORS
//   The CSV parser is forgiving about formatting and strict about data:
//     - it handles quoted fields with commas, Windows line endings and blank lines
//     - it trims spaces around every field
//     - a bad row (wrong number of columns, "19x9" as a year, duplicate ID...)
//       is SKIPPED and described in LoadResult::errors with its line number;
//       the rest of the file still loads
//     - only a missing/unreadable file or a wrong header makes the whole load
//       fail (LoadResult::ok == false)
//
// CSV FORMAT (data/songs.csv)
//   id,title,artist,album,genre,tags,year,bpm
//   S001,Blinding Lights,The Weeknd,After Hours,pop,upbeat;retro;driving,2019,171
//   S042,"Take Me Home, Country Roads",John Denver,...   <- quotes protect commas
//   Tags are separated by semicolons.
//
// COST OF EACH OPERATION (n = number of songs)
//   loadFromFile / loadFromStream     O(n)
//   findById / findByTitle            O(1) average (hash map lookups)
//   newestAdded / oldestAdded         O(n)  (copy the vector)
//   titleAZ / titleZA                 O(n log n)  (std::sort)
//   addSong                           O(1) amortized (vector append + 2 hash inserts)
// ============================================================================

#ifndef SPOTILITE_LOADER_H
#define SPOTILITE_LOADER_H

#include "Song.h"

#include <cstddef>        // std::size_t
#include <iosfwd>         // forward declarations of std::istream / std::ostream
#include <string>
#include <unordered_map>  // hash maps for O(1) lookup
#include <vector>

// ----------------------------------------------------------------------------
// loader:: text and CSV helpers
//
// Small, general-purpose functions the Catalog uses while parsing. They're
// public (rather than hidden in Loader.cpp) so other modules can apply exactly
// the same rules. For example, FavoritesBST uses normalizeTitle() so that
// "Mango" and "mango" are the same favorite, and Player code can use
// parseTags() on what the user types.
//
// They live in the `loader` namespace so their short names (trim, toLower)
// can't clash with helpers that have the same name in Roberto's files.
// ----------------------------------------------------------------------------
namespace loader {

// Returns s without spaces, tabs or newlines at either end:
//   "  a b \n" -> "a b". Spaces in the middle are kept; "   " -> "".
std::string trim(const std::string& s);

// Returns a lowercase copy of the string: "AbC-1" -> "abc-1".
// Only A-Z are changed; any other byte (digits, punctuation, accented
// letters stored as UTF-8) is copied as-is.
std::string toLower(const std::string& s);

// Returns a title's lookup key: trimmed, lowercased, and every run of
// spaces inside collapsed to a single space.
//   "  Blinding   LIGHTS "  ->  "blinding lights"
// Two titles that differ only by case or spacing get the same key, so they
// count as the same song.
std::string normalizeTitle(const std::string& title);

// Returns true if title a comes before title b alphabetically, ignoring
// case (a strict "less than", usable with std::sort). Used to sort titles A-Z
// so lowercase titles like "bad guy" sort among the B's instead of after
// every capitalized title (plain std::string < would put all 'a'-'z' after 'Z').
bool titleLess(const std::string& a, const std::string& b);

// Returns the tags in a ';'-separated field, each one cleaned:
//   "Upbeat; retro;;driving;UPBEAT; "  ->  {"upbeat", "retro", "driving"}
// Each tag is trimmed and lowercased; empty pieces and repeats are dropped;
// the first-seen order is kept.
std::vector<std::string> parseTags(const std::string& field);

// Returns the same cleanup as parseTags(), for tags already in a vector
// (e.g. from addSong()): {"  Chill ", "chill", ""} -> {"chill"}.
std::vector<std::string> normalizeTags(const std::vector<std::string>& tags);

// Safely converts text to an int, e.g. a year or BPM the user typed.
//   text   the whole string must be a number (whitespace around it is allowed)
//   out    receives the number on success; left UNCHANGED on failure
// Returns true on success:
//   "42" -> true, out = 42      " -7 " -> true, out = -7
//   "" / "12abc" / "+5" / "4 2" / "99999999999" (too big) -> false
// Never throws (unlike std::stoi), so bad input can't crash the program.
bool parseInt(const std::string& text, int& out);

// Splits one CSV line into fields (written into `fields`, which is cleared
// first), following the usual CSV quoting rules:
//   a,b,c                  -> {"a", "b", "c"}
//   a,"b, c",d             -> {"a", "b, c", "d"}     (comma inside quotes)
//   "say ""hi""",x         -> {"say \"hi\"", "x"}    ("" means one quote)
//   a,,                    -> {"a", "", ""}          (empty fields kept)
// Fields are NOT trimmed here; the caller does that.
// Returns true on success; false if a quote is opened and never closed (a
// malformed row), in which case `fields` holds no usable data.
bool splitCsvLine(const std::string& line, std::vector<std::string>& fields);

// Returns a one-line summary for "Now playing" messages, e.g.
//   "Blinding Lights - The Weeknd (After Hours, 2019) [pop, 171 BPM]"
// If the album is empty it's left out: "Kids - MGMT (2007) [indie, 123 BPM]".
std::string describeSong(const Song& song);

} // namespace loader

// The four ways the user can browse the catalog (menu options in the player).
enum class BrowseOrder {
    NewestAdded,  // most recently added first (reverse insertion order)
    OldestAdded,  // insertion order: first CSV row first
    TitleAZ,      // alphabetical by title, ignoring case
    TitleZA       // reverse alphabetical by title, ignoring case
};

// What happened during a load. Example after loading a file with one bad row:
//   ok = true, loaded = 49, skipped = 1,
//   errors = {"line 12: year '19x9' is not a whole number"}
struct LoadResult {
    bool ok = false;                  // false if the file couldn't be read or the header is wrong
    std::size_t loaded = 0;           // rows that became songs
    std::size_t skipped = 0;          // malformed or duplicate rows that were left out
    std::vector<std::string> errors;  // one human-readable message per problem, with line numbers
};

// What happened when adding a song. Check `ok` first:
//   ok == true   -> `song` is the stored song with its new ID (e.g. S051).
//                   Pass it on to the SimilarityGraph so it gets edges too.
//   ok == false  -> `error` says why it was rejected (e.g. "year must be ...").
struct AddSongResult {
    bool ok = false;
    Song song;
    std::string error;
};

class Catalog {
public:
    // Valid ranges for incoming data. Anything outside them is rejected, so a
    // typo like year 20019 or bpm 0 can't get into the catalog.
    static constexpr int kMinYear = 1900;
    static constexpr int kMaxYear = 2100;
    static constexpr int kMinBpm = 1;
    static constexpr int kMaxBpm = 400;
    static constexpr std::size_t kColumnCount = 8;  // id,title,artist,album,genre,tags,year,bpm

    // ------------------------------------------------------------------------
    // Loading
    // ------------------------------------------------------------------------

    // Loads the catalog from a CSV file.
    //   path     e.g. "data/songs.csv". A relative path is relative to the
    //            folder the program is RUN from, so run it from the project root.
    // Returns: a LoadResult.
    //   ok == false -> the file couldn't be opened, or it is empty, or its
    //                  header isn't id,title,artist,album,genre,tags,year,bpm.
    //                  errors explains why; the catalog is left EMPTY.
    //   ok == true  -> loaded songs are in the catalog. Bad rows (wrong field
    //                  count, non-numeric year, duplicate ID/title...) were
    //                  skipped and each one is described in errors, with its
    //                  line number ("line 12: ...").
    // Edge cases: always REPLACES the previous contents (old songs, pointers
    //   from findById/findByTitle, and ID numbering are all reset first).
    //   Handles Windows line endings, a UTF-8 byte-order mark and blank lines.
    // O(total characters in the file).
    LoadResult loadFromFile(const std::string& path);

    // Same as loadFromFile(), but reads CSV text from any input stream
    // (the unit tests use std::istringstream, so no files are needed).
    //   in       the stream to read until its end
    // Returns / edge cases: exactly as loadFromFile().
    LoadResult loadFromStream(std::istream& in);

    // Removes every song and resets ID numbering (next new ID is S001).
    // Pointers from findById/findByTitle become invalid.
    void clear();

    // ------------------------------------------------------------------------
    // Lookup
    // ------------------------------------------------------------------------

    // Returns the number of songs. O(1).
    std::size_t size() const;

    // Returns true if there are no songs (before loading, or after a failed
    // load). O(1).
    bool empty() const;

    // Returns every song in insertion order (oldest first), by const
    // reference: no copy is made, and the catalog can't be changed through it.
    // Edge case: addSong() may move the vector's elements, so don't keep
    // iterators or element pointers from it across an addSong() call. (The
    // reference itself stays valid as long as the Catalog exists.)
    const std::vector<Song>& songs() const;

    // Returns true if a song has exactly this ID. Same matching rules as
    // findById(). O(1) average.
    bool containsId(const std::string& id) const;

    // Finds a song by its ID.
    //   id       e.g. "S001". EXACT match: case-sensitive and not trimmed, so
    //            "s001" or " S001" are not found (trim user input first with
    //            loader::trim).
    // Returns: a pointer to the stored song, or nullptr if no song has that ID
    //   (including ""). Always check for nullptr before using it.
    // The pointer stays valid until clear() or a reload; adding songs does not
    //   invalidate it (hash map elements don't move). O(1) average.
    const Song* findById(const std::string& id) const;

    // Finds a song by its title, the way a user would type it.
    //   title    any capitalization and spacing: "  BLINDING   lights " finds
    //            "Blinding Lights". Partial titles are NOT matched.
    // Returns: a pointer to the stored song, or nullptr if there is no such
    //   title (including "" or only spaces). Same validity rule as findById().
    // Example:
    //   if (const Song* s = catalog.findByTitle(input)) { play(*s); }
    // O(length of title) to normalize + O(1) average lookup.
    const Song* findByTitle(const std::string& title) const;

    // ------------------------------------------------------------------------
    // Browsing
    // Each function returns a NEW vector (a copy) in the requested order; the
    // catalog itself is never reordered, so browsing A-Z doesn't affect
    // "newest added". All four return an empty vector for an empty catalog.
    // ------------------------------------------------------------------------

    // Returns all songs, most recently added first (reverse insertion order).
    // O(n).
    std::vector<Song> newestAdded() const;

    // Returns all songs in insertion order (first CSV row first). O(n).
    std::vector<Song> oldestAdded() const;

    // Returns all songs sorted by title A-Z, ignoring case ("bad guy" sorts
    // among the B's). Uses std::sort: O(n log n).
    std::vector<Song> titleAZ() const;

    // Returns all songs sorted by title Z-A, ignoring case. O(n log n).
    std::vector<Song> titleZA() const;

    // Returns all songs in the given order: calls one of the four functions
    // above. Handy for a menu where the user picks the order:
    //   std::vector<Song> list = catalog.browse(BrowseOrder::TitleAZ);
    std::vector<Song> browse(BrowseOrder order) const;

    // Prints songs as a numbered table:
    //   #    ID     Title                         Artist          Genre   Year  BPM
    //   1.   S001   Blinding Lights               The Weeknd      pop     2019  171
    //   out      where to print, usually std::cout
    //   songs    the songs to print, in the order given
    // Edge cases: an empty list prints "  (no songs)". Long titles/artists are
    //   shortened to keep the columns aligned. The stream's formatting
    //   settings are restored afterwards.
    // static: it doesn't need a Catalog object (FavoritesBST reuses it).
    static void printSongs(std::ostream& out, const std::vector<Song>& songs);

    // Prints a heading such as "Title A-Z (50 songs)" followed by the table
    // from printSongs(), with the songs in the given order.
    //   out      where to print, usually std::cout
    //   order    one of the four BrowseOrder values
    // Edge case: an empty catalog prints the heading with 0 and "(no songs)".
    void printBrowse(std::ostream& out, BrowseOrder order) const;

    // ------------------------------------------------------------------------
    // Adding songs
    // ------------------------------------------------------------------------

    // Adds a new song (e.g. one the user typed in) with the next free ID.
    //   title, artist, genre   required (not blank after trimming)
    //   album                  may be empty
    //   tags                   may be empty; to turn the user's text
    //                          "chill; retro" into a list use loader::parseTags
    //   year                   kMinYear-kMaxYear (1900-2100)
    //   bpm                    kMinBpm-kMaxBpm (1-400)
    //   (to read year/bpm from user text safely, use loader::parseInt)
    // What it does: trims every field, lowercases genre and tags, removes
    //   empty/duplicate tags, checks the rules, gives the song the next
    //   sequential ID (S051, S052, ...) and stores it in all three structures.
    // Returns: an AddSongResult.
    //   ok == true  -> song is the stored, cleaned song with its new ID. Pass
    //                  it to the SimilarityGraph so the new song gets edges.
    //   ok == false -> error says why, e.g. "title \"Kids\" already exists
    //                  (S051)" or "bpm must be between 1 and 400 (got 0)".
    // Edge cases: a rejected song changes nothing and doesn't use up an ID.
    //   Titles must be unique ignoring case and extra spaces.
    // Example:
    //   AddSongResult r = catalog.addSong("Kids", "MGMT", "Oracular Spectacular",
    //                                     "indie", {"synth", "retro"}, 2007, 123);
    //   if (r.ok) graph.addSong(r.song); else std::cout << r.error;
    // O(1) average (plus the length of the input).
    AddSongResult addSong(const std::string& title,
                          const std::string& artist,
                          const std::string& album,
                          const std::string& genre,
                          const std::vector<std::string>& tags,
                          int year,
                          int bpm);

    // Returns the ID the next successful addSong() will use, e.g. "S051"
    // after loading S001-S050, or "S001" for an empty catalog. Changes
    // nothing ("peek" = look without taking).
    std::string peekNextId() const;

private:
    // Cleans `song` in place (trim fields, lowercase genre/tags) and checks
    // every rule above except uniqueness. Returns "" if the song is valid,
    // otherwise a message such as "bpm must be between 1 and 400 (got 0)".
    // Shared by the CSV loader and addSong() so both apply the same rules.
    static std::string normalizeAndValidate(Song& song);

    // The ONLY place songs enter the catalog. Checks that the ID and the
    // normalized title are not taken, then adds the song to songs_, byId_ and
    // titleToId_ together, so the three structures always agree.
    // Returns "" on success, otherwise an error message.
    std::string insert(const Song& song);

    std::vector<Song> songs_;                                 // insertion order
    std::unordered_map<std::string, Song> byId_;              // "S001" -> song
    std::unordered_map<std::string, std::string> titleToId_;  // "blinding lights" -> "S001"

    // Largest N seen in any ID of the form "S<N>" (e.g. 50 after loading
    // S001..S050). The next new song gets N + 1, so new IDs never collide
    // with existing ones.
    int maxIdNumber_ = 0;
};

#endif // SPOTILITE_LOADER_H

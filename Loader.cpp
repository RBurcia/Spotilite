// ============================================================================
// Loader.cpp: implementation of the song Catalog (see Loader.h for the overview)
// Owner: Nicolas
// ============================================================================
//
// HOW THIS FILE IS ORGANIZED
//   1. Private helpers (anonymous namespace): small tools used only in this file
//   2. loader:: helpers: trim, toLower, CSV splitting, safe int parsing, ...
//   3. Catalog loading: reading data/songs.csv line by line
//   4. Catalog lookup: find by ID / title
//   5. Catalog browsing: the four sort orders and table printing
//   6. Catalog adding: addSong() and ID generation
//
// THE BIG IDEA
//   Every song, whether it comes from the CSV file or from addSong(), takes the
//   same path into the catalog:
//
//     raw text --> Song struct --> normalizeAndValidate() --> insert()
//                                  (clean + check rules)      (store in all 3
//                                                               structures)
//
//   Using one path means a song loaded from the file and a song typed in by the
//   user are cleaned and checked by exactly the same rules.
// ============================================================================

#include "Loader.h"

#include <algorithm>      // std::sort, std::max, std::lexicographical_compare
#include <cctype>         // std::isspace, std::tolower, std::isdigit
#include <charconv>       // std::from_chars (fast, exception-free number parsing)
#include <fstream>        // std::ifstream (reading the CSV file)
#include <iomanip>        // std::setw, std::setfill (table columns, zero-padded IDs)
#include <istream>
#include <ostream>
#include <sstream>        // std::ostringstream / std::istringstream
#include <unordered_set>  // remembering which tags were already seen

// ============================================================================
// 1. PRIVATE HELPERS
// An anonymous namespace makes these visible only inside this .cpp file, so
// they can't clash with functions of the same name in other files.
// ============================================================================
namespace {

// The exact header row the CSV must start with (compared ignoring case/spaces).
const char* const kExpectedHeader[Catalog::kColumnCount] = {
    "id", "title", "artist", "album", "genre", "tags", "year", "bpm"};

// std::isspace / std::tolower have undefined behavior for negative char values,
// which happen with non-ASCII bytes (e.g. UTF-8 accented letters). Casting to
// unsigned char first makes them safe for any input.
bool isSpace(char c) {
    return std::isspace(static_cast<unsigned char>(c)) != 0;
}

char lowerChar(char c) {
    return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
}

// Lowercases, trims and collapses inner whitespace in ONE pass:
//   "  Blinding   LIGHTS "  ->  "blinding lights"
// How: copy characters one at a time. When we see whitespace we don't copy it
// right away; we just remember "a space is pending". The pending space is
// written only when another real character follows. So:
//   - leading spaces are dropped (nothing has been written yet),
//   - a run of spaces in the middle becomes a single ' ',
//   - trailing spaces are dropped (no character comes after them).
std::string normalizeText(const std::string& s) {
    std::string out;
    out.reserve(s.size());  // at most s.size() characters, so allocate once
    bool pendingSpace = false;
    for (char c : s) {
        if (isSpace(c)) {
            pendingSpace = !out.empty();  // ignore leading whitespace
            continue;
        }
        if (pendingSpace) {
            out += ' ';
            pendingSpace = false;
        }
        out += lowerChar(c);
    }
    return out;  // trailing whitespace never gets flushed
}

// Extracts the number from an ID: "S051" -> 51.
// Returns -1 for anything that isn't 'S' followed by 1 to 9 digits
// (e.g. "X12", "S", "S12a"); such IDs are allowed in the CSV but don't take
// part in automatic numbering. The 9-digit limit keeps the value inside int.
int idNumber(const std::string& id) {
    if (id.size() < 2 || id.size() > 10 || id[0] != 'S') return -1;
    for (std::size_t i = 1; i < id.size(); ++i) {
        if (!std::isdigit(static_cast<unsigned char>(id[i]))) return -1;
    }
    int n = 0;
    return loader::parseInt(id.substr(1), n) ? n : -1;
}

// Builds an ID from a number, zero-padded to at least 3 digits:
//   51 -> "S051",   7 -> "S007",   1234 -> "S1234"
std::string formatId(int number) {
    std::ostringstream os;
    os << 'S' << std::setw(3) << std::setfill('0') << number;
    return os.str();
}

// True if the split first line is exactly id,title,...,bpm (in that order),
// ignoring capitalization and spaces around each name (" ID " is fine).
bool isExpectedHeader(const std::vector<std::string>& fields) {
    if (fields.size() != Catalog::kColumnCount) return false;
    for (std::size_t i = 0; i < fields.size(); ++i) {
        if (loader::toLower(loader::trim(fields[i])) != kExpectedHeader[i]) return false;
    }
    return true;
}

// Sorting rule for the A-Z browse: compare titles ignoring case; if two titles
// are equal, the smaller ID goes first. The tie-breaker means the sorted order
// never depends on luck (std::sort is not "stable", so without it equal titles
// could come out in any order).
bool titleThenIdLess(const Song& a, const Song& b) {
    if (loader::titleLess(a.title, b.title)) return true;
    if (loader::titleLess(b.title, a.title)) return false;
    return a.id < b.id;  // titles equal ignoring case
}

// Shortens text that is too wide for its table column:
//   fit("Mark Ronson feat. Bruno Mars", 25) -> "Mark Ronson feat. Brun..."
std::string fit(const std::string& s, std::size_t width) {
    if (s.size() <= width) return s;
    return s.substr(0, width - 3) + "...";
}

} // namespace

// ============================================================================
// 2. loader:: HELPERS (declared in Loader.h; see there for examples)
// ============================================================================
namespace loader {

// Walk `begin` forward past leading whitespace and `end` backward past trailing
// whitespace, then copy what's between them. If the string is all whitespace
// the two meet and the result is "".
std::string trim(const std::string& s) {
    std::size_t begin = 0;
    std::size_t end = s.size();  // one past the last character to keep
    while (begin < end && isSpace(s[begin])) ++begin;
    while (end > begin && isSpace(s[end - 1])) --end;
    return s.substr(begin, end - begin);
}

std::string toLower(const std::string& s) {
    std::string out = s;
    for (char& c : out) c = lowerChar(c);  // `char&` changes the copy in place
    return out;
}

std::string normalizeTitle(const std::string& title) {
    return normalizeText(title);
}

// std::lexicographical_compare is "dictionary order": it compares the first
// characters, and only if they're equal moves on to the second, and so on.
// If one string runs out first (a prefix), the shorter one comes first.
// We give it a custom character comparison that lowercases both sides first,
// so 'B' and 'b' count as the same letter.
bool titleLess(const std::string& a, const std::string& b) {
    return std::lexicographical_compare(
        a.begin(), a.end(), b.begin(), b.end(),
        [](char x, char y) {
            // Compare as unsigned so bytes >= 128 (UTF-8) sort after ASCII
            // instead of being treated as negative numbers.
            return static_cast<unsigned char>(lowerChar(x)) <
                   static_cast<unsigned char>(lowerChar(y));
        });
}

// Clean each tag, then keep it only if it's non-empty and we haven't kept the
// same tag already. `seen` is a hash set, so the "already kept?" check is O(1).
// seen.insert(tag).second is true only when the tag was NOT in the set yet.
std::vector<std::string> normalizeTags(const std::vector<std::string>& tags) {
    std::vector<std::string> out;
    std::unordered_set<std::string> seen;
    for (const std::string& raw : tags) {
        std::string tag = normalizeText(raw);
        if (!tag.empty() && seen.insert(tag).second) out.push_back(tag);
    }
    return out;
}

// std::getline with ';' as the delimiter reads the field one tag at a time:
// "upbeat;retro;driving" -> "upbeat", "retro", "driving".
std::vector<std::string> parseTags(const std::string& field) {
    std::vector<std::string> pieces;
    std::string piece;
    std::istringstream in(field);
    while (std::getline(in, piece, ';')) pieces.push_back(piece);
    return normalizeTags(pieces);
}

// std::from_chars reads as many digits as it can and reports:
//   ec  - an error code (e.g. result_out_of_range if the number won't fit in int)
//   ptr - where it stopped reading
// We accept the number only if there's no error AND it stopped at the very end,
// which rejects inputs like "12abc" (it would stop at 'a').
// Unlike std::stoi, from_chars never throws exceptions, so bad CSV data can't
// crash the program.
bool parseInt(const std::string& text, int& out) {
    const std::string t = trim(text);
    if (t.empty()) return false;
    const char* first = t.data();
    const char* last = first + t.size();
    int value = 0;
    const auto [ptr, ec] = std::from_chars(first, last, value);
    if (ec != std::errc() || ptr != last) return false;  // junk or overflow
    out = value;  // only written on success
    return true;
}

// A small "state machine" that reads the line one character at a time and
// remembers one thing: are we currently inside double quotes?
//
//   OUTSIDE quotes:  ','  ends the current field
//                    '"'  switches to INSIDE
//                    else add the character to the current field
//   INSIDE quotes:   '""' (two quotes) adds one literal quote character
//                    '"'  (single) switches back to OUTSIDE
//                    else add the character, INCLUDING commas
//
// Example: S042,"Take Me Home, Country Roads",John Denver
//   S042                 outside -> field 1 = "S042"
//   "Take Me Home,       inside  -> the comma is kept as text
//    Country Roads"      closing quote -> back outside
//   ,John Denver         outside -> field 2 done, field 3 = "John Denver"
//   Result: {"S042", "Take Me Home, Country Roads", "John Denver"}
bool splitCsvLine(const std::string& line, std::vector<std::string>& fields) {
    fields.clear();
    std::string current;    // the field being built
    bool inQuotes = false;  // the state
    for (std::size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        if (inQuotes) {
            if (c == '"') {
                if (i + 1 < line.size() && line[i + 1] == '"') {
                    current += '"';  // "" inside quotes is a literal quote
                    ++i;             // skip the second quote of the pair
                } else {
                    inQuotes = false;
                }
            } else {
                current += c;
            }
        } else if (c == ',') {
            fields.push_back(current);  // a comma outside quotes ends the field
            current.clear();
        } else if (c == '"') {
            inQuotes = true;
        } else {
            current += c;
        }
    }
    if (inQuotes) return false;  // the line ended while still inside quotes
    fields.push_back(current);   // the last field has no comma after it
    return true;
}

std::string describeSong(const Song& song) {
    std::ostringstream os;
    os << song.title << " - " << song.artist << " (";
    if (!song.album.empty()) os << song.album << ", ";  // singles may have no album
    os << song.year << ") [" << song.genre << ", " << song.bpm << " BPM]";
    return os.str();
}

} // namespace loader

// ============================================================================
// 3. CATALOG: LOADING
// ============================================================================

LoadResult Catalog::loadFromFile(const std::string& path) {
    clear();  // loading always replaces the old contents
    std::ifstream in(path);
    if (!in) {  // file missing, misspelled, or not readable
        LoadResult result;  // ok stays false
        result.errors.push_back("cannot open file '" + path + "'");
        return result;
    }
    return loadFromStream(in);
}

// Reads the CSV one line at a time. For every line:
//   1. Clean up the raw line (Windows "\r", byte-order mark, blank lines).
//   2. The first non-blank line must be the header; otherwise the whole load fails.
//   3. Every later line is split into 8 fields, converted into a Song, cleaned,
//      checked and stored. A bad row is skipped with a message; it doesn't stop
//      the rest of the file from loading.
LoadResult Catalog::loadFromStream(std::istream& in) {
    clear();
    LoadResult result;

    // Small helper (a lambda) used for every bad row: record why and count it.
    // [&result] means the lambda can modify the `result` variable above.
    auto skipRow = [&result](const std::string& message) {
        result.errors.push_back(message);
        ++result.skipped;
    };

    std::string line;
    std::vector<std::string> fields;  // reused for every line, avoids reallocating
    std::size_t lineNo = 0;           // for error messages ("line 12: ...")
    bool headerSeen = false;

    while (std::getline(in, line)) {
        ++lineNo;

        // Files saved on Windows end each line with "\r\n"; getline removes the
        // '\n' but leaves the '\r', which would end up glued to the bpm field.
        if (!line.empty() && line.back() == '\r') line.pop_back();

        // Some editors (e.g. Excel, Notepad) put 3 invisible bytes, the UTF-8
        // "byte order mark", at the very start of a file. Without removing it the
        // header's first column would read as "?id" instead of "id".
        if (lineNo == 1 && line.rfind("\xEF\xBB\xBF", 0) == 0) line.erase(0, 3);

        if (loader::trim(line).empty()) continue;  // ignore blank lines anywhere

        const std::string where = "line " + std::to_string(lineNo) + ": ";

        // ---- Header row ----
        if (!headerSeen) {
            if (!loader::splitCsvLine(line, fields) || !isExpectedHeader(fields)) {
                // Wrong or missing header: we can't trust which column is which,
                // so refuse the whole file rather than load garbage.
                result.errors.push_back(where +
                    "expected header 'id,title,artist,album,genre,tags,year,bpm'");
                clear();
                return result;  // ok == false
            }
            headerSeen = true;
            continue;
        }

        // ---- Data row: split into fields ----
        if (!loader::splitCsvLine(line, fields)) {
            skipRow(where + "unterminated quoted field");
            continue;
        }
        if (fields.size() != kColumnCount) {
            skipRow(where + "expected " + std::to_string(kColumnCount) +
                    " fields but found " + std::to_string(fields.size()));
            continue;
        }

        // ---- Fields -> Song (columns are in the order of the header) ----
        Song song;
        song.id = fields[0];
        song.title = fields[1];
        song.artist = fields[2];
        song.album = fields[3];
        song.genre = fields[4];
        song.tags = loader::parseTags(fields[5]);
        if (!loader::parseInt(fields[6], song.year)) {
            skipRow(where + "year '" + loader::trim(fields[6]) + "' is not a whole number");
            continue;
        }
        if (!loader::parseInt(fields[7], song.bpm)) {
            skipRow(where + "bpm '" + loader::trim(fields[7]) + "' is not a whole number");
            continue;
        }

        // ---- Clean, check the rules, then store ----
        // Each step returns "" on success or an error message; the second step
        // only runs if the first one succeeded.
        std::string error = normalizeAndValidate(song);
        if (error.empty()) error = insert(song);
        if (!error.empty()) {
            skipRow(where + error);
            continue;
        }
        ++result.loaded;
    }

    // getline() stops both at the normal end of file and on a real read error
    // (e.g. disk failure). bad() tells those apart; on a real error the data is
    // incomplete, so discard it.
    if (in.bad()) {
        result.errors.push_back("read error after line " + std::to_string(lineNo));
        clear();
        result.loaded = 0;
        return result;
    }
    if (!headerSeen) {  // file had no lines, or only blank ones
        result.errors.push_back("file is empty (missing header row)");
        return result;
    }
    result.ok = true;  // file read fine (individual rows may still have been skipped)
    return result;
}

void Catalog::clear() {
    songs_.clear();
    byId_.clear();
    titleToId_.clear();
    maxIdNumber_ = 0;  // so the next new song is S001 again
}

// Cleans the song, then checks the rules one at a time and reports the FIRST
// problem found. (Uniqueness of ID and title is checked later by insert(),
// because it needs to look at the songs already stored.)
std::string Catalog::normalizeAndValidate(Song& song) {
    // Clean: remove stray spaces; genre and tags become lowercase so that
    // "Pop" and "pop" count as the same genre everywhere.
    song.id = loader::trim(song.id);
    song.title = loader::trim(song.title);
    song.artist = loader::trim(song.artist);
    song.album = loader::trim(song.album);
    song.genre = normalizeText(song.genre);
    song.tags = loader::normalizeTags(song.tags);

    // Check: required text fields, then numeric ranges.
    if (song.id.empty()) return "id is empty";
    if (song.title.empty()) return "title is empty";
    if (song.artist.empty()) return "artist is empty";
    if (song.genre.empty()) return "genre is empty";
    if (song.year < kMinYear || song.year > kMaxYear) {
        return "year must be between " + std::to_string(kMinYear) + " and " +
               std::to_string(kMaxYear) + " (got " + std::to_string(song.year) + ")";
    }
    if (song.bpm < kMinBpm || song.bpm > kMaxBpm) {
        return "bpm must be between " + std::to_string(kMinBpm) + " and " +
               std::to_string(kMaxBpm) + " (got " + std::to_string(song.bpm) + ")";
    }
    return "";  // all good
}

// The single entry point into the catalog's storage.
// First make sure nothing is duplicated, THEN update all three structures, so
// there's never a moment where a song is in one structure but not the others.
std::string Catalog::insert(const Song& song) {
    // ID must be unique: it's the key of byId_ and identifies songs everywhere.
    if (byId_.count(song.id) != 0) return "duplicate id '" + song.id + "'";

    // Title must be unique (ignoring case/spacing): titleToId_ can only map a
    // title to ONE song, and the user picks songs by title.
    const std::string key = loader::normalizeTitle(song.title);
    const auto existing = titleToId_.find(key);
    if (existing != titleToId_.end()) {
        return "title \"" + song.title + "\" already exists (" + existing->second + ")";
    }

    songs_.push_back(song);            // 1. insertion order (for newest/oldest)
    byId_.emplace(song.id, song);      // 2. ID -> song
    titleToId_.emplace(key, song.id);  // 3. normalized title -> ID

    // Remember the highest "S<number>" so new IDs continue after it.
    // idNumber() returns -1 for IDs without that shape, which never wins max().
    maxIdNumber_ = std::max(maxIdNumber_, idNumber(song.id));
    return "";
}

// ============================================================================
// 4. CATALOG: LOOKUP
// ============================================================================

std::size_t Catalog::size() const { return songs_.size(); }

bool Catalog::empty() const { return songs_.empty(); }

const std::vector<Song>& Catalog::songs() const { return songs_; }

bool Catalog::containsId(const std::string& id) const {
    return byId_.count(id) != 0;  // count() is 0 or 1 for an unordered_map
}

// find() returns an iterator to the matching entry, or end() if there is none.
// it->second is the Song stored for that key; we return its address.
const Song* Catalog::findById(const std::string& id) const {
    const auto it = byId_.find(id);
    return it == byId_.end() ? nullptr : &it->second;
}

// Two O(1) hash lookups: normalized title -> ID (titleToId_), then ID -> Song
// (byId_ via findById).
const Song* Catalog::findByTitle(const std::string& title) const {
    const auto it = titleToId_.find(loader::normalizeTitle(title));
    return it == titleToId_.end() ? nullptr : findById(it->second);
}

// ============================================================================
// 5. CATALOG: BROWSING
// All four functions copy songs_ and return the copy, so the caller can't
// change the catalog's real order by accident.
// ============================================================================

// rbegin()/rend() walk the vector backwards, so the copy starts with the
// newest song.
std::vector<Song> Catalog::newestAdded() const {
    return std::vector<Song>(songs_.rbegin(), songs_.rend());
}

std::vector<Song> Catalog::oldestAdded() const {
    return songs_;  // already in insertion order
}

std::vector<Song> Catalog::titleAZ() const {
    std::vector<Song> out = songs_;
    std::sort(out.begin(), out.end(), titleThenIdLess);  // O(n log n)
    return out;
}

// Same sort with the comparison flipped: "a comes first if b < a".
std::vector<Song> Catalog::titleZA() const {
    std::vector<Song> out = songs_;
    std::sort(out.begin(), out.end(),
              [](const Song& a, const Song& b) { return titleThenIdLess(b, a); });
    return out;
}

std::vector<Song> Catalog::browse(BrowseOrder order) const {
    switch (order) {
        case BrowseOrder::NewestAdded: return newestAdded();
        case BrowseOrder::OldestAdded: return oldestAdded();
        case BrowseOrder::TitleAZ:     return titleAZ();
        case BrowseOrder::TitleZA:     return titleZA();
    }
    return oldestAdded();  // unreachable; keeps -Wreturn-type quiet
}

// Prints a fixed-width table. std::left + std::setw(N) pads each value with
// spaces to N characters so the columns line up; fit() shortens values that
// are too long so they can't push the next column over.
void Catalog::printSongs(std::ostream& out, const std::vector<Song>& songs) {
    if (songs.empty()) {
        out << "  (no songs)\n";
        return;
    }
    // std::left stays switched on for the stream after we return, which would
    // change how the caller's own later output looks. Save the stream's
    // formatting flags now and restore them at the end.
    const std::ios::fmtflags savedFlags = out.flags();
    out << std::left
        << "  " << std::setw(5) << "#" << std::setw(7) << "ID"
        << std::setw(30) << "Title" << std::setw(26) << "Artist"
        << std::setw(12) << "Genre" << std::setw(6) << "Year" << "BPM\n";
    for (std::size_t i = 0; i < songs.size(); ++i) {
        const Song& s = songs[i];
        out << "  " << std::setw(5) << (std::to_string(i + 1) + ".")
            << std::setw(7) << s.id
            << std::setw(30) << fit(s.title, 29)   // width - 1 leaves a space
            << std::setw(26) << fit(s.artist, 25)  // between columns
            << std::setw(12) << fit(s.genre, 11)
            << std::setw(6) << s.year << s.bpm << '\n';
    }
    out.flags(savedFlags);
}

void Catalog::printBrowse(std::ostream& out, BrowseOrder order) const {
    const char* heading = "";
    switch (order) {
        case BrowseOrder::NewestAdded: heading = "Newest added"; break;
        case BrowseOrder::OldestAdded: heading = "Oldest added"; break;
        case BrowseOrder::TitleAZ:     heading = "Title A-Z"; break;
        case BrowseOrder::TitleZA:     heading = "Title Z-A"; break;
    }
    out << heading << " (" << size() << " songs)\n";
    printSongs(out, browse(order));
}

// ============================================================================
// 6. CATALOG: ADDING SONGS
// ============================================================================

// Returns "S" + (highest number so far + 1), e.g. "S051" after S001..S050.
// The first candidate is always free in practice, since every existing S<number>
// ID is at most maxIdNumber_. The loop is a safety net: if the ID were ever
// taken, it would keep counting up instead of returning a duplicate.
std::string Catalog::peekNextId() const {
    for (int n = maxIdNumber_ + 1;; ++n) {
        std::string id = formatId(n);
        if (byId_.count(id) == 0) return id;
    }
}

// Builds a Song from the arguments and sends it down the same path as a CSV
// row: normalizeAndValidate() then insert(). The ID is only "used up" when
// insert() succeeds, because maxIdNumber_ changes inside insert(). A rejected
// song therefore doesn't create a gap in the numbering.
AddSongResult Catalog::addSong(const std::string& title,
                               const std::string& artist,
                               const std::string& album,
                               const std::string& genre,
                               const std::vector<std::string>& tags,
                               int year,
                               int bpm) {
    AddSongResult result;  // ok starts false
    Song song;
    song.id = peekNextId();
    song.title = title;
    song.artist = artist;
    song.album = album;
    song.genre = genre;
    song.tags = tags;
    song.year = year;
    song.bpm = bpm;

    std::string error = normalizeAndValidate(song);
    if (error.empty()) error = insert(song);
    if (!error.empty()) {
        result.error = error;
        return result;
    }
    result.ok = true;
    result.song = song;  // the cleaned version, exactly as stored
    return result;
}

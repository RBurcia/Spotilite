# =============================================================================
# Makefile for Spotilite (CS 210 console music player)
# =============================================================================
#
# WHAT THIS FILE IS
#   Instructions for the `make` tool, which compiles the project. Instead of
#   typing long g++ commands, you type a short target name:
#
#     make               build the player (needs Roberto's main.cpp, Player.cpp, SimilarityGraph.cpp)
#     make run           build and start the player
#     make test_nicolas  build and run Nicolas's unit tests (works without Roberto's files)
#     make test_roberto  build and run Roberto's unit tests (SimilarityGraph, Player)
#     make test          run every test target
#     make clean         remove build output (.o, .d and executables)
#
#   On Windows the program is called mingw32-make instead of make. It works
#   from PowerShell, cmd or Git Bash. Run it from the project's root folder.
#
# HOW MAKE WORKS (the short version)
#   The file is a list of RULES:
#
#     target: prerequisites
#     <TAB>command to build the target
#
#   make only reruns a command if the target is missing or older than one of
#   its prerequisites. So after editing Loader.cpp, `make` recompiles only
#   Loader.o and relinks, instead of recompiling everything.
#   (Command lines MUST start with a real TAB character, not spaces.)
#
# HOW THE PROJECT IS COMPILED: two stages
#   1. compile: every .cpp file becomes a .o "object file" (machine code for
#      that file alone)
#   2. link:    the .o files are joined into one program (spotilite or
#      nicolas_tests). Linking is where "undefined reference" errors come
#      from: a function was called but no .o file defines it.
# =============================================================================

# ---- Compiler settings -------------------------------------------------------
# CXX       the C++ compiler to use
# CXXFLAGS  options for compiling:
#             -std=c++17   the C++ version the course requires
#             -Wall -Wextra -pedantic   turn on lots of helpful warnings
#             -g           include debug info (for gdb / the VS Code debugger)
# CPPFLAGS  options for the preprocessor (the #include step):
#             -I.          look for headers in the project root folder
#             -MMD -MP     also write a .d file for each .cpp listing which
#                          headers it includes (see the -include line at the end)
CXX      := g++
CXXFLAGS := -std=c++17 -Wall -Wextra -pedantic -g
CPPFLAGS := -I. -MMD -MP

# ---- Program names -----------------------------------------------------------
APP      := spotilite
TEST_BIN := nicolas_tests
ROBERTO_TEST_BIN := roberto_tests

# ---- Windows vs. Mac/Linux differences ---------------------------------------
# Windows sets the environment variable OS to "Windows_NT".
# On Windows:
#   - programs end in .exe, so g++ writes spotilite.exe, not spotilite
#   - recipes always run in cmd.exe, so the same commands work from
#     PowerShell, cmd and Git Bash. (Without this, make would use sh when
#     Git Bash is on the PATH and cmd otherwise, and `rm` only exists in sh.)
#   - files are deleted with cmd's `del`. $(subst /,\,...) turns forward
#     slashes into backslashes, because cmd would read the / in tests/... as
#     an option flag. 2>NUL hides "Could Not Find" messages, and the leading -
#     tells make to carry on even if there was nothing to delete.
# On Mac/Linux, $(RM) is make's built-in "rm -f".
ifeq ($(OS),Windows_NT)
  EXE := .exe
  # Always run recipes with cmd.exe, so the same commands work from PowerShell,
  # cmd and Git Bash (rm only exists in Git Bash).
  SHELL := cmd.exe
  CLEAN_CMD = -del /Q /F $(subst /,\,$(CLEAN_FILES)) 2>NUL
else
  CLEAN_CMD = $(RM) $(CLEAN_FILES)
endif

# Add the .exe ending (empty on Mac/Linux) to the program names.
APP      := $(APP)$(EXE)
TEST_BIN := $(TEST_BIN)$(EXE)
ROBERTO_TEST_BIN := $(ROBERTO_TEST_BIN)$(EXE)

# Everything `make clean` deletes: object files, dependency files and programs.
# tests/nicolas_tests$(EXE) is what VS Code's Run button builds next to the test file.
CLEAN_FILES = *.o *.d tests/*.o tests/*.d $(APP) $(TEST_BIN) $(ROBERTO_TEST_BIN) tests/nicolas_tests$(EXE) tests/roberto_tests$(EXE)

# ---- Source files ------------------------------------------------------------
# $(VAR:.cpp=.o) means "the same list, with .cpp replaced by .o", e.g.
# Loader.cpp FavoritesBST.cpp -> Loader.o FavoritesBST.o

# Nicolas's modules: Catalog (Loader), FavoritesBST, Recommender.
# They don't depend on Player or SimilarityGraph.
NICOLAS_SRCS := Loader.cpp FavoritesBST.cpp Recommender.cpp
NICOLAS_OBJS := $(NICOLAS_SRCS:.cpp=.o)

# The player is built from every top-level .cpp, so Roberto's files
# (main.cpp, Player.cpp, SimilarityGraph.cpp, ...) are picked up automatically.
# $(wildcard *.cpp) lists the .cpp files that exist in the root folder right
# now; files in tests/ are not included.
APP_SRCS := $(wildcard *.cpp)
APP_OBJS := $(APP_SRCS:.cpp=.o)

# The unit tests: the test file plus Nicolas's modules (no main.cpp needed,
# because the test file has its own main()).
TEST_SRCS := tests/nicolas_tests.cpp
TEST_OBJS := $(TEST_SRCS:.cpp=.o)

# Roberto's modules and unit tests: Player and SimilarityGraph, which use
# Nicolas's modules too (but not main.cpp; the test file has its own main()).
ROBERTO_SRCS := Player.cpp SimilarityGraph.cpp
ROBERTO_OBJS := $(ROBERTO_SRCS:.cpp=.o)
ROBERTO_TEST_SRCS := tests/roberto_tests.cpp
ROBERTO_TEST_OBJS := $(ROBERTO_TEST_SRCS:.cpp=.o)

# ---- Targets -----------------------------------------------------------------
# .PHONY marks targets that are names of actions, not files. Without it, a
# file that happened to be called "clean" or "test" would stop the rule from
# running ("clean is up to date").
.PHONY: all run test test_nicolas test_roberto clean

# The first rule in the file is the default: plain `make` means `make all`.
all: $(APP)

# Build the player. Until Roberto adds main.cpp there's no main() to link,
# so instead of a confusing linker error, stop with a clear message.
# $(error ...) makes make stop and print the message.
#
# Automatic variables used in the recipes below:
#   $@  the target being built (e.g. spotilite.exe)
#   $^  all of its prerequisites (e.g. every .o file)
#   $<  just the first prerequisite (e.g. the one .cpp file)
ifeq ($(wildcard main.cpp),)
$(APP):
	$(error main.cpp not found yet - it is Roberto's part. Run 'make test_nicolas' to build and test Nicolas's modules)
else
$(APP): $(APP_OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^
endif

# Build the player if needed, then start it.
run: $(APP)
	./$(APP)

# Link the test program from the test file's .o plus Nicolas's module .o files.
$(TEST_BIN): $(TEST_OBJS) $(NICOLAS_OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^

# Build the test program if needed, then run it. The tests exit with code 1 if
# any check fails, which makes `make` report an error too.
test_nicolas: $(TEST_BIN)
	./$(TEST_BIN)

# Roberto's unit tests: SimilarityGraph and Player.
$(ROBERTO_TEST_BIN): $(ROBERTO_TEST_OBJS) $(ROBERTO_OBJS) $(NICOLAS_OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^

test_roberto: $(ROBERTO_TEST_BIN)
	./$(ROBERTO_TEST_BIN)

# Every test target.
test: test_nicolas test_roberto

# Pattern rule: how to turn ANY .cpp into its .o (compile only, -c = no linking).
# For example, Loader.o is built from Loader.cpp with:
#   g++ -I. -MMD -MP -std=c++17 -Wall -Wextra -pedantic -g -c Loader.cpp -o Loader.o
%.o: %.cpp
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

# Delete build output (see CLEAN_FILES and CLEAN_CMD above).
clean:
	$(CLEAN_CMD)

# Header dependencies. -MMD (above) writes a .d file next to each .o, listing the
# headers that .cpp includes, e.g. "Loader.o: Loader.cpp Loader.h Song.h".
# Including those files here teaches make that editing Song.h means every .o
# that includes it must be recompiled. The leading - means "don't complain if
# the .d files don't exist yet" (before the first build).
-include $(APP_OBJS:.o=.d) $(TEST_OBJS:.o=.d) $(ROBERTO_TEST_OBJS:.o=.d)

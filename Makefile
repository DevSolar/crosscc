.POSIX:
.SILENT:
.SUFFIXES:
.SUFFIXES: .c .o


# ----------- #
# Definitions #
# ----------- #

EXECUTABLES = crosscc test/crosscc_test

TARGETS = $(EXECUTABLES) check-win-api compile_commands.json

CC = clang

PREFIX  = /usr/local
BINDIR  = $(PREFIX)/bin
DATADIR = $(PREFIX)/share/crosscc
DESTDIR =
INSTALL = install

CFLAGS = -std=c11 -Weverything -g -I ./src \
         -DCROSSCC_DATADIR=\"$(DATADIR)\" \
         -Wno-c++-keyword \
         -Wno-cast-align \
         -Wno-cast-qual \
         -Wno-covered-switch-default \
         -Wno-implicit-void-ptr-cast \
         -Wno-pre-c11-compat \
         -Wno-unknown-warning-option \
         -Wno-unsafe-buffer-usage \
         -Wno-unused-macros \
         -Wno-used-but-marked-unused

MODULES = src/cmdline \
          src/config \
          src/context \
          src/execute \
          src/expand \
          src/options \
          src/sysroot \
          src/utils

TEST_MODULES = test/cmdline_test \
               test/config_test \
               test/context_test \
               test/execute_test \
               test/expand_test \
               test/options_test \
               test/sysroot_test \
               test/utils_test

SUPPORT_FILES = src/support/cc.h \
                src/support/greatest.h \
                src/support/mkdir_p.h \
                src/support/lonesha256.h \
                src/support/solog.h

DEPS = $(EXECUTABLES:=.d) $(MODULES:=.d) $(TEST_MODULES:=.d)

JSON = $(EXECUTABLES:=.json) $(MODULES:=.json) $(TEST_MODULES:=.json)


# ----- #
# Rules #
# ----- #

all: $(TARGETS)

FORCE:

clean: FORCE
	$(RM) check-win-api compile_commands.json
	$(RM) $(EXECUTABLES:=.o) $(EXECUTABLES:=.d) $(EXECUTABLES:=.json) $(EXECUTABLES)
	$(RM) $(MODULES:=.o) $(TEST_MODULES:=.o)
	$(RM) $(MODULES:=.d) $(TEST_MODULES:=.d)
	$(RM) $(MODULES:=.json) $(TEST_MODULES:=.json)

mrproper: clean
	$(RM) $(SUPPORT_FILES)

test: test/crosscc_test FORCE
	./test/crosscc_test

install: crosscc
	$(INSTALL) -d "$(DESTDIR)$(BINDIR)"
	$(INSTALL) -m 755 crosscc "$(DESTDIR)$(BINDIR)/crosscc"
	$(INSTALL) -d "$(DESTDIR)$(DATADIR)/ini"
	$(INSTALL) -m 644 ini/*.ini "$(DESTDIR)$(DATADIR)/ini/"
	set -e; \
	links=$$(awk ' \
		function trim(s) { sub(/^[ \t]+/, "", s); sub(/[ \t\r]+$$/, "", s); return s } \
		function val(s,    q) { \
			s = trim(s); q = substr(s, 1, 1); \
			if (q == "\"" || q == "\047") { s = substr(s, 2); sub(q ".*$$", "", s); return s } \
			sub(/[ \t]*#.*$$/, "", s); sub(/(^|[ \t]);.*$$/, "", s); return trim(s) \
		} \
		function scan(p, d, depth,    ln, s, i, k, v, n, j, inc, a) { \
			if (depth > 8) return; \
			s = ""; \
			while ((getline ln < p) > 0) { \
				ln = trim(ln); \
				if (ln ~ /^\[/) { sub(/^\[/, "", ln); sub(/\].*$$/, "", ln); s = trim(ln); continue } \
				if (ln ~ /^[#;]/ || ln !~ /[:=]/) continue; \
				i = match(ln, /[:=]/); k = trim(substr(ln, 1, i - 1)); v = val(substr(ln, i + 1)); \
				if (s == "settings" && k == "include" && v != "") { \
					n = split(v, a, ";"); \
					for (j = 1; j <= n; j++) { \
						inc = trim(a[j]); if (inc == "") continue; \
						if (inc !~ /\.ini$$/) inc = inc ".ini"; \
						scan(d "/inc/" inc, d, depth + 1) \
					} \
				} else if (k == "binary" && s != "") { \
					has_bin[s] = (v != "") \
				} \
			} \
			close(p) \
		} \
		BEGIN { \
			sec = ""; \
			while ((getline ln < ARGV[1]) > 0) { \
				ln = trim(ln); \
				if (ln ~ /^\[/) { sub(/^\[/, "", ln); sub(/\].*$$/, "", ln); sec = trim(ln); continue } \
				if (sec == "modes" && ln !~ /^[#;]/ && ln ~ /[:=]/) { \
					i = match(ln, /[:=]/); k = trim(substr(ln, 1, i - 1)); v = val(substr(ln, i + 1)); \
					if (k != "" && v != "") { modes[++nm] = k; mode_sec[k] = v; print "cr" k } \
				} \
			} \
			close(ARGV[1]); \
			if (nm == 0) exit 1; \
			for (ai = 2; ai < ARGC; ai++) { \
				f = ARGV[ai]; t = f; sub(/^.*\//, "", t); sub(/\.ini$$/, "", t); \
				if (t == "config" || t == "crosscc") continue; \
				d = f; sub(/\/[^\/]*$$/, "", d); \
				split("", has_bin); \
				scan(f, d, 0); \
				for (mi = 1; mi <= nm; mi++) { \
					m = modes[mi]; \
					if (has_bin[mode_sec[m]]) print t "-cr" m \
				} \
			} \
			exit 0 \
		}' ini/config.ini ini/*.ini); \
	for link in $$links; do \
		ln -sf crosscc "$(DESTDIR)$(BINDIR)/$$link"; \
	done

uninstall:
	set -e; \
	modes=$$(awk ' \
		function trim(s) { sub(/^[ \t]+/, "", s); sub(/[ \t\r]+$$/, "", s); return s } \
		function val(s,    q) { \
			s = trim(s); q = substr(s, 1, 1); \
			if (q == "\"" || q == "\047") { s = substr(s, 2); sub(q ".*$$", "", s); return s } \
			sub(/[ \t]*#.*$$/, "", s); sub(/(^|[ \t]);.*$$/, "", s); return trim(s) \
		} \
		BEGIN { \
			for (ai = 1; ai < ARGC; ai++) { \
				sec = ""; \
				while ((getline ln < ARGV[ai]) > 0) { \
					ln = trim(ln); \
					if (ln ~ /^\[/) { sub(/^\[/, "", ln); sub(/\].*$$/, "", ln); sec = trim(ln); continue } \
					if (sec == "modes" && ln !~ /^[#;]/ && ln ~ /[:=]/) { \
						i = match(ln, /[:=]/); k = trim(substr(ln, 1, i - 1)); v = val(substr(ln, i + 1)); \
						if (k != "" && v != "" && !seen[k]++) print k \
					} \
				} \
				close(ARGV[ai]) \
			} \
			exit 0 \
		}' ini/config.ini "$(DESTDIR)$(DATADIR)/ini/config.ini"); \
	for m in $$modes; do \
		$(RM) "$(DESTDIR)$(BINDIR)/cr$$m"; \
	done; \
	for f in ini/*.ini "$(DESTDIR)$(DATADIR)/ini"/*.ini; do \
		[ -f "$$f" ] || continue; \
		t=$${f##*/}; t=$${t%.ini}; \
		case "$$t" in config|crosscc) continue ;; esac; \
		for m in $$modes; do \
			$(RM) "$(DESTDIR)$(BINDIR)/$$t-cr$$m"; \
		done; \
	done
	$(RM) "$(DESTDIR)$(BINDIR)/crosscc"
	$(RM) -r "$(DESTDIR)$(DATADIR)"

check-win-api: $(EXECUTABLES:=.c) $(MODULES:=.c) Makefile $(SUPPORT_FILES)
	echo "CC    $@"
	x86_64-w64-mingw32-clang $(CFLAGS) -fsyntax-only $(EXECUTABLES:=.c) $(MODULES:=.c)
	touch $@

compile_commands.json: $(EXECUTABLES:=.o) $(MODULES:=.o)
	echo "IDX   $@"
	echo "[" > $@
	cat $(JSON) | sed '$$s/,$$//' >> $@
	echo "]" >> $@

crosscc: crosscc.o $(MODULES:=.o)
	echo "LD    $@"
	$(CC) $(CFLAGS) $(LDFLAGS) crosscc.o $(MODULES:=.o) -o $@

test/crosscc_test: test/crosscc_test.o $(TEST_MODULES:=.o) $(MODULES:=.o)
	echo "LD    $@"
	$(CC) $(CFLAGS) $(LDFLAGS) test/crosscc_test.o $(TEST_MODULES:=.o) $(MODULES:=.o) -o $@

$(MODULES:=.o) $(TEST_MODULES:=.o) $(EXECUTABLES:=.o): Makefile $(SUPPORT_FILES)

.c.o:
	echo "CC    $@"
	$(CC) $(CFLAGS) -MMD -MF $(@:.o=.d) -MJ $*.json -c $< -o $@

$(DEPS):
	touch $@

include $(DEPS)


# ------------- #
# Support files #
# ------------- #

# Convenient Containers v1.4.3
src/support/cc.h:
	echo "GET   $(@F)"
	curl -sSL "https://raw.githubusercontent.com/JacksonAllan/CC/refs/tags/v1.4.3/$(@F)" -o $@

# GreaTest v1.5.0
src/support/greatest.h:
	echo "GET   $(@F)"
	curl -sSL "https://raw.githubusercontent.com/silentbicycle/greatest/refs/tags/v1.5.0/$(@F)" -o $@

# Mkdir_p v1.0
src/support/mkdir_p.h:
	echo "GET   $(@F)"
	curl -sSL "https://raw.githubusercontent.com/DevSolar/mkdir_p/refs/tags/v1.1/$(@F)" -o $@

# LoneSHA256
src/support/lonesha256.h:
	echo "GET   $(@F)"
	curl -sSL "https://raw.githubusercontent.com/DevSolar/lonesha256/refs/tags/latest/$(@F)" -o $@

# SoLog v10
src/support/solog.h:
	echo "GET   $(@F)"
	curl -sSL "https://raw.githubusercontent.com/DevSolar/solog/refs/tags/v10/$(@F)" -o $@

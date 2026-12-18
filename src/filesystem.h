#ifndef CROSSCC_FILESYSTEM_H
#define CROSSCC_FILESYSTEM_H

#include "support/cc_include.h"

#include <stdbool.h>
#include <stdio.h>

/* returns true if 'filename' identifies a readable, regular file */
bool file_readable( char const * filename );
/* returns true if 'dirname' identifies a readable directory */
bool dir_readable( char const * dirname );
/* appends 'part' to 'path', inserting or deduplicating a '/' separator as needed */
void path_join( string * path, char const * part );

/* read line (which may be continuated by '\' prior to newline),
 * returns negative on error, zero on EOF, and line number on success
 * re-using string object for memory efficiency
 */
int get_line( FILE * fh, string * line, int * lineno );

/* given a list of candidates, consisting of one environment variable
 * and one pathname, the function goes through the candidate list,
 * expanding the environment variable, appending the pathname, and
 * checking if a file of that name exists. If the environment variable
 * consists of a list of paths (like PATH does), the function checks
 * all combinations. It returns the first candidate that resolves to
 * an existing file, or an empty string if none is found. Failure to
 * expand an environment variable given fails the candidate.
 */
typedef struct
{
    char const * env;
    char const * path;
} candidate_t;

string find_first( vec( candidate_t ) candidates );

#endif

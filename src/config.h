#ifndef CROSSCC_SRC_CONFIG_H
#define CROSSCC_SRC_CONFIG_H

#include <stdbool.h>

bool load_ini( void );
bool resolve_mode( void );
bool load_target_ini( void );
void list_targets( void );
bool list_links( void );

#endif

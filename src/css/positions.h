#ifndef SB_CSS_POSITIONS_H
#define SB_CSS_POSITIONS_H

#include "core/internal.h"

typedef struct { size_t forward, reverse, type_forward, type_reverse; } sb_css_position;
typedef struct { int a, b; } sb_css_anb;

bool sb_css_parse_anb(const char *s, size_t length, sb_css_anb *out);
bool sb_css_anb_matches(sb_css_anb formula, size_t position);
sb_css_position *sb_css_positions(sb_arena *scratch, const sb_document *doc,
                                  bool needs_types, sb_style_budget *budget,
                                  int (*charge)(sb_view *, sb_style_budget *));

#endif

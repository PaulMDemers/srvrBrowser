#ifndef SRVR_BROWSER_CSS_COLOR_H
#define SRVR_BROWSER_CSS_COLOR_H

/* Return one for a supported color. The low three bytes hold RGB.
 * The high byte holds transparency, with zero for an opaque result. */
int sb_css_named_color(const char *s, int *out);
int sb_css_hue(const char *s, int allow_transparency, int *out);

/* p follows the last channel. Parse optional whitespace, an optional
 * alpha channel in the function's syntax and the closing parenthesis. */
int sb_css_finish_color(const char *p, int comma, int allow_transparency, int rgb, int *out);

#endif

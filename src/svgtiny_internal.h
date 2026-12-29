/*
 * This file is part of Libsvgtiny
 * Licensed under the MIT License,
 *                http://opensource.org/licenses/mit-license.php
 * Copyright 2008 James Bursa <james@semichrome.net>
 */

#ifndef SVGTINY_INTERNAL_H
#define SVGTINY_INTERNAL_H

#include <stdbool.h>

#include <dom/dom.h>

#include "svgtiny.h"

#ifndef UNUSED
#define UNUSED(x) ((void) (x))
#endif

/** Longest name of an element that is used, with its end */
#define ID_SIZE 96
/** Most lengths in a list of dashes */
#define DASH_MAX 16
/** Most elements inside each other */
#define DEPTH_MAX 64
/** Most elements that are drawn, with those that are drawn again by use */
#define ELEMENTS_MAX 60000
/** Most strings that the style of one element refers to */
#define KEPT_MAX 40

/** Part of a text that belongs to the document or to a style sheet */
struct svgtiny_text {
	const char *s;	/**< NULL if there is nothing */
	size_t n;
};

/** Value of fill or stroke */
struct svgtiny_paint_value {
	enum {
		PAINT_NONE,
		PAINT_COLOUR,
		PAINT_CURRENT	/**< the value of the color property */
	} kind;			/**< also what replaces a wrong address */
	svgtiny_colour colour;
	float opacity;
	char id[ID_SIZE];	/**< gradient or pattern, or an empty text */
};

/** Kinds of elements */
enum svgtiny_element {
	ELEMENT_NONE,
	ELEMENT_A,
	ELEMENT_CIRCLE,
	ELEMENT_CLIP_PATH,
	ELEMENT_ELLIPSE,
	ELEMENT_FILTER,
	ELEMENT_G,
	ELEMENT_LINE,
	ELEMENT_LINEAR,
	ELEMENT_MASK,
	ELEMENT_PATH,
	ELEMENT_PATTERN,
	ELEMENT_POLYGON,
	ELEMENT_POLYLINE,
	ELEMENT_RADIAL,
	ELEMENT_RECT,
	ELEMENT_STOP,
	ELEMENT_STYLE,
	ELEMENT_SVG,
	ELEMENT_SWITCH,
	ELEMENT_SYMBOL,
	ELEMENT_TEXT,
	ELEMENT_TSPAN,
	ELEMENT_USE
};

/** Attributes that an element uses as text */
enum svgtiny_value {
	VALUE_D, VALUE_POINTS, VALUE_X, VALUE_Y, VALUE_WIDTH, VALUE_HEIGHT,
	VALUE_CX, VALUE_CY, VALUE_R, VALUE_RX, VALUE_RY, VALUE_X1, VALUE_Y1,
	VALUE_X2, VALUE_Y2, VALUE_DX, VALUE_DY, VALUE_VIEW_BOX, VALUE_RATIO,
	VALUE_HREF, VALUE_TRANSFORM, VALUE_CSS_TRANSFORM, VALUE_ORIGIN,
	VALUE_FULL_MATRIX, VALUE_FULL_ORIGIN, VALUE_ID, VALUE_CLASS,
	VALUE_FILTER,
	VALUE_COUNT
};

/** Rectangle that transforms refer to */
enum svgtiny_box {
	BOX_VIEW,
	BOX_FILL,
	BOX_STROKE
};

/** Style of an element that is not passed on to its children */
struct svgtiny_own {
	struct svgtiny_text value[VALUE_COUNT];
	bool hidden;			/**< display is none */
	bool overflows;			/**< overflow is visible */
	bool fixed_stroke;		/**< the matrix does not scale strokes */
	bool mask_alpha;
	char blend[16];			/**< mix-blend-mode or empty */
	bool isolated;
	char mask_mode;			/**< a, l or 0 for that of the mask */
	enum svgtiny_box box;
	float opacity;
	struct svgtiny_paint_value stop_colour;
	struct svgtiny_paint_value background;	/**< of the root element */
	float stop_opacity;
	struct svgtiny_paint_value flood, light;
	float flood_opacity;
	char clip[ID_SIZE], mask[ID_SIZE];
	struct svgtiny_text shape;	/**< clip-path without an address */
	dom_string *kept[KEPT_MAX];	/**< owners of the values */
	unsigned int kept_count;
};

struct svgtiny_rule;

/** Element that a use element draws at this moment */
struct svgtiny_active {
	const dom_element *element;
	const struct svgtiny_active *outer;
};

/** What all elements of a document share */
struct svgtiny_parse {
	dom_document *document;
	struct svgtiny_diagram *diagram;	/**< Gets the shapes */
	struct svgtiny_rule *rule;		/**< Rules of style sheets */
	unsigned int rule_count;
	char *sheet[KEPT_MAX];			/**< Texts of style sheets */
	unsigned int sheet_count;
	unsigned int elements;		/**< Number of elements looked at */
	bool measuring;			/**< Only the places of paths count */
	bool clipping;			/**< A clipping shape is made */
	unsigned int servers;		/**< Patterns and clips being made */
	const struct svgtiny_active *active;	/**< Elements being used */
	bool failed;			/**< There is no memory */
};

/** Style and place of an element, which its children start with */
struct svgtiny_state {
	struct svgtiny_parse *parse;
	unsigned int depth;
	float ctm[6];			/**< Matrix to the diagram */
	float viewport_width, viewport_height;
	int clip;			/**< Place in the clips, or none */

	struct svgtiny_paint_value fill, stroke;
	svgtiny_colour colour;
	float stroke_width, fill_opacity, stroke_opacity, miter_limit;
	float dash[DASH_MAX], dash_start;
	unsigned int dash_count;
	/** First letters of the values */
	char fill_rule, clip_rule, linecap, linejoin, anchor;
	bool stroke_first;		/**< paint-order */
	bool invisible;			/**< visibility */
	bool filter_srgb;		/**< color-interpolation-filters */
	float font_size;
	bool bold, italic;
	enum svgtiny_family family;
};

/* svgtiny.c */
void svgtiny_multiply(const float a[6], const float b[6], float out[6]);
void svgtiny_apply(const float m[6], float *x, float *y);
void svgtiny_start_state(struct svgtiny_state *state,
		struct svgtiny_parse *parse);
void svgtiny_inherit_state(struct svgtiny_state *state, dom_element *element,
		struct svgtiny_parse *parse);
void *svgtiny_grow(void *list, unsigned int count, size_t size);
svgtiny_code svgtiny_read_document(const char *buffer, size_t size,
		dom_document **document);
struct svgtiny_diagram *svgtiny_draw_target(dom_element *element,
		const struct svgtiny_state *state);
void svgtiny_draw_children(dom_element *element,
		const struct svgtiny_state *state);
void svgtiny_fit_box(const struct svgtiny_own *own, float width, float height,
		float m[6], float *inner_width, float *inner_height);
void svgtiny_path_box(const float *p, unsigned int n, const float m[6],
		float box[4]);

/* svgtiny_style.c */
void svgtiny_read_style(dom_element *element, struct svgtiny_state *state,
		struct svgtiny_own *own);
void svgtiny_end_style(struct svgtiny_own *own);
void svgtiny_read_sheets(struct svgtiny_parse *parse, dom_node *root);
void svgtiny_free_sheets(struct svgtiny_parse *parse);
enum svgtiny_element svgtiny_element_type(dom_node *node);
dom_element *svgtiny_find(struct svgtiny_parse *parse, const char *id);
bool svgtiny_get_id(struct svgtiny_text text, char id[ID_SIZE]);
bool svgtiny_get_attribute(dom_element *element, const char *name, char *text,
		size_t size);
float svgtiny_length(struct svgtiny_text text, const struct svgtiny_state *state,
		float whole, float other);
bool svgtiny_parse_transform(struct svgtiny_text text, bool css,
		const struct svgtiny_state *state, const float size[2],
		float m[6]);
unsigned int svgtiny_numbers(struct svgtiny_text text, float *out,
		unsigned int count);

/* svgtiny_paint.c */
int svgtiny_make_paint(const struct svgtiny_state *state, const char *id,
		const float *p, unsigned int n, const float *to_diagram,
		svgtiny_colour *colour, float *opacity);

/* svgtiny_filter.c */
struct svgtiny_filtering *svgtiny_make_filtering(struct svgtiny_text text,
		const struct svgtiny_state *state, const float box[4]);
void svgtiny_free_filtering(struct svgtiny_filtering *filtering);

/* svgtiny_parse.c */
svgtiny_code svgtiny_parse_poly_points(const char *data, size_t datalen,
		float *pointv, unsigned int *pointc);
svgtiny_code svgtiny_parse_color(const char *text, size_t textlen,
		svgtiny_colour *c, float *alpha);
svgtiny_code svgtiny_parse_number(const char *text, const char **textend,
		float *value);

/* svgtiny_path.c */
svgtiny_code svgtiny_parse_path_data(const char *text, size_t textlen,
		float **pointv, unsigned int *pointc);

#endif

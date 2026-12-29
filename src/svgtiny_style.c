/*
 * This file is part of Libsvgtiny
 * Licensed under the MIT License,
 *                http://opensource.org/licenses/mit-license.php
 */

/**
 * \file
 * Attributes, style sheets and values of elements.
 */

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "svgtiny_internal.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/** Most rules in all style sheets of a document */
#define RULES_MAX 4000
/** Largest number that is used */
#define FAR 1e9f

/** Rule of a style sheet */
struct svgtiny_rule {
	struct svgtiny_text selector;
	struct svgtiny_text body;
	unsigned int weight;	/**< Specificity, then place in the sheets */
};

/** Attributes and properties. The first ones are kept as text. */
enum what {
	WHAT_COLOR = VALUE_COUNT,
	WHAT_FILL, WHAT_STROKE, WHAT_STROKE_WIDTH, WHAT_FILL_OPACITY,
	WHAT_STROKE_OPACITY, WHAT_FILL_RULE, WHAT_CLIP_RULE, WHAT_LINECAP,
	WHAT_LINEJOIN, WHAT_MITER, WHAT_DASHES, WHAT_DASH_START, WHAT_ANCHOR,
	WHAT_PAINT_ORDER, WHAT_VISIBILITY, WHAT_FONT_SIZE, WHAT_FONT_WEIGHT,
	WHAT_FONT_STYLE, WHAT_FONT_FAMILY, WHAT_DISPLAY, WHAT_OVERFLOW,
	WHAT_VECTOR_EFFECT, WHAT_BOX, WHAT_OPACITY, WHAT_STOP_COLOR,
	WHAT_STOP_OPACITY, WHAT_FLOOD_COLOR, WHAT_FLOOD_OPACITY,
	WHAT_LIGHT_COLOR, WHAT_FILTER_COLORS, WHAT_BACKGROUND, WHAT_CLIP, WHAT_MASK, WHAT_MASK_TYPE, WHAT_MASK_MODE, WHAT_BLEND, WHAT_ISOLATION, WHAT_STYLE,
	WHAT_NOTHING
};

/** Name that can be used in one or both ways */
struct name {
	const char *name;
	short attribute, property;
};

#define ONLY_ATTRIBUTE(v) v, WHAT_NOTHING
#define BOTH(v) v, v

/** All names in the order of strcmp */
static const struct name names[] = {
	{ "background", WHAT_NOTHING, WHAT_BACKGROUND },
	{ "background-color", WHAT_NOTHING, WHAT_BACKGROUND },
	{ "class", ONLY_ATTRIBUTE(VALUE_CLASS) },
	{ "clip-path", BOTH(WHAT_CLIP) },
	{ "clip-rule", BOTH(WHAT_CLIP_RULE) },
	{ "color", BOTH(WHAT_COLOR) },
	{ "color-interpolation-filters", BOTH(WHAT_FILTER_COLORS) },
	{ "cx", BOTH(VALUE_CX) },
	{ "cy", BOTH(VALUE_CY) },
	{ "d", ONLY_ATTRIBUTE(VALUE_D) },
	{ "display", BOTH(WHAT_DISPLAY) },
	{ "dx", ONLY_ATTRIBUTE(VALUE_DX) },
	{ "dy", ONLY_ATTRIBUTE(VALUE_DY) },
	{ "fill", BOTH(WHAT_FILL) },
	{ "fill-opacity", BOTH(WHAT_FILL_OPACITY) },
	{ "fill-rule", BOTH(WHAT_FILL_RULE) },
	{ "filter", BOTH(VALUE_FILTER) },
	{ "flood-color", BOTH(WHAT_FLOOD_COLOR) },
	{ "flood-opacity", BOTH(WHAT_FLOOD_OPACITY) },
	{ "font-family", BOTH(WHAT_FONT_FAMILY) },
	{ "font-size", BOTH(WHAT_FONT_SIZE) },
	{ "font-style", BOTH(WHAT_FONT_STYLE) },
	{ "font-weight", BOTH(WHAT_FONT_WEIGHT) },
	{ "height", BOTH(VALUE_HEIGHT) },
	{ "href", ONLY_ATTRIBUTE(VALUE_HREF) },
	{ "id", ONLY_ATTRIBUTE(VALUE_ID) },
	{ "isolation", BOTH(WHAT_ISOLATION) },
	{ "lighting-color", BOTH(WHAT_LIGHT_COLOR) },
	{ "mask", BOTH(WHAT_MASK) },
	{ "mask-mode", BOTH(WHAT_MASK_MODE) },
	{ "mask-type", BOTH(WHAT_MASK_TYPE) },
	{ "mix-blend-mode", BOTH(WHAT_BLEND) },
	{ "ns-matrix", ONLY_ATTRIBUTE(VALUE_FULL_MATRIX) },
	{ "ns-origin", ONLY_ATTRIBUTE(VALUE_FULL_ORIGIN) },
	{ "opacity", BOTH(WHAT_OPACITY) },
	{ "overflow", BOTH(WHAT_OVERFLOW) },
	{ "paint-order", BOTH(WHAT_PAINT_ORDER) },
	{ "points", ONLY_ATTRIBUTE(VALUE_POINTS) },
	{ "preserveAspectRatio", ONLY_ATTRIBUTE(VALUE_RATIO) },
	{ "r", BOTH(VALUE_R) },
	{ "rx", BOTH(VALUE_RX) },
	{ "ry", BOTH(VALUE_RY) },
	{ "stop-color", BOTH(WHAT_STOP_COLOR) },
	{ "stop-opacity", BOTH(WHAT_STOP_OPACITY) },
	{ "stroke", BOTH(WHAT_STROKE) },
	{ "stroke-dasharray", BOTH(WHAT_DASHES) },
	{ "stroke-dashoffset", BOTH(WHAT_DASH_START) },
	{ "stroke-linecap", BOTH(WHAT_LINECAP) },
	{ "stroke-linejoin", BOTH(WHAT_LINEJOIN) },
	{ "stroke-miterlimit", BOTH(WHAT_MITER) },
	{ "stroke-opacity", BOTH(WHAT_STROKE_OPACITY) },
	{ "stroke-width", BOTH(WHAT_STROKE_WIDTH) },
	{ "style", ONLY_ATTRIBUTE(WHAT_STYLE) },
	{ "text-anchor", BOTH(WHAT_ANCHOR) },
	{ "transform", VALUE_TRANSFORM, VALUE_CSS_TRANSFORM },
	{ "transform-box", BOTH(WHAT_BOX) },
	{ "transform-origin", BOTH(VALUE_ORIGIN) },
	{ "vector-effect", BOTH(WHAT_VECTOR_EFFECT) },
	{ "viewBox", ONLY_ATTRIBUTE(VALUE_VIEW_BOX) },
	{ "visibility", BOTH(WHAT_VISIBILITY) },
	{ "width", BOTH(VALUE_WIDTH) },
	{ "x", BOTH(VALUE_X) },
	{ "x1", ONLY_ATTRIBUTE(VALUE_X1) },
	{ "x2", ONLY_ATTRIBUTE(VALUE_X2) },
	{ "xlink:href", ONLY_ATTRIBUTE(VALUE_HREF) },
	{ "y", BOTH(VALUE_Y) },
	{ "y1", ONLY_ATTRIBUTE(VALUE_Y1) },
	{ "y2", ONLY_ATTRIBUTE(VALUE_Y2) }
};

/** Name of an element */
struct element_name {
	const char *name;
	enum svgtiny_element type;
};

/** Names of elements in the order of strcmp */
static const struct element_name element_names[] = {
	{ "a", ELEMENT_A },
	{ "circle", ELEMENT_CIRCLE },
	{ "clipPath", ELEMENT_CLIP_PATH },
	{ "ellipse", ELEMENT_ELLIPSE },
	{ "filter", ELEMENT_FILTER },
	{ "g", ELEMENT_G },
	{ "line", ELEMENT_LINE },
	{ "linearGradient", ELEMENT_LINEAR },
	{ "mask", ELEMENT_MASK },
	{ "path", ELEMENT_PATH },
	{ "pattern", ELEMENT_PATTERN },
	{ "polygon", ELEMENT_POLYGON },
	{ "polyline", ELEMENT_POLYLINE },
	{ "radialGradient", ELEMENT_RADIAL },
	{ "rect", ELEMENT_RECT },
	{ "stop", ELEMENT_STOP },
	{ "style", ELEMENT_STYLE },
	{ "svg", ELEMENT_SVG },
	{ "switch", ELEMENT_SWITCH },
	{ "symbol", ELEMENT_SYMBOL },
	{ "text", ELEMENT_TEXT },
	{ "tspan", ELEMENT_TSPAN },
	{ "use", ELEMENT_USE }
};

/** Tell if a character is a space. */
static bool is_space(char c)
{
	return c == ' ' || (c >= '\t' && c <= '\r');
}

/** Tell if a character can be in a name. */
static bool is_name(char c)
{
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
			(c >= '0' && c <= '9') || c == '-' || c == '_' ||
			(c & 0x80) != 0;
}

/** Remove the spaces around a text. */
static struct svgtiny_text trim(struct svgtiny_text t)
{
	while (t.n > 0 && is_space(*t.s)) {
		t.s++;
		t.n--;
	}
	while (t.n > 0 && is_space(t.s[t.n - 1]))
		t.n--;
	return t;
}

/** Tell if a text is a word, in capitals or not. */
static bool is(struct svgtiny_text t, const char *word)
{
	return strlen(word) == t.n && strncasecmp(t.s, word, t.n) == 0;
}

/** Tell if a word is in a text. */
static bool has(struct svgtiny_text t, const char *word)
{
	size_t n = strlen(word);

	for (; t.n >= n; t.s++, t.n--)
		if (strncasecmp(t.s, word, n) == 0)
			return true;
	return false;
}

/** Compare a text with a name in a table. */
static int compare(struct svgtiny_text t, const char *name)
{
	int r = strncmp(t.s, name, t.n);

	return r != 0 ? r : name[t.n] == '\0' ? 0 : -1;
}

/** Find an attribute or property. */
static enum what find_name(struct svgtiny_text t, bool property)
{
	int low = 0, high = sizeof(names) / sizeof(*names) - 1;

	while (low <= high) {
		int mid = (low + high) / 2, r = compare(t, names[mid].name);

		if (r == 0)
			return property ? names[mid].property :
					names[mid].attribute;
		if (r < 0)
			high = mid - 1;
		else
			low = mid + 1;
	}
	return WHAT_NOTHING;
}

/* library internal interface */
enum svgtiny_element svgtiny_element_type(dom_node *node)
{
	int low = 0, high = sizeof(element_names) / sizeof(*element_names) - 1;
	enum svgtiny_element type = ELEMENT_NONE;
	dom_node_type kind = DOM_TEXT_NODE;
	dom_string *name = NULL;
	struct svgtiny_text t;

	if (dom_node_get_node_type(node, &kind) != DOM_NO_ERR ||
			kind != DOM_ELEMENT_NODE)
		return type;
	if (dom_node_get_node_name(node, &name) != DOM_NO_ERR || name == NULL)
		return type;
	t.s = dom_string_data(name);
	t.n = dom_string_byte_length(name);
	if (t.n > 4 && memcmp(t.s, "svg:", 4) == 0) {
		t.s += 4;
		t.n -= 4;
	}
	while (low <= high && type == ELEMENT_NONE) {
		int mid = (low + high) / 2;
		int r = compare(t, element_names[mid].name);

		if (r == 0)
			type = element_names[mid].type;
		else if (r < 0)
			high = mid - 1;
		else
			low = mid + 1;
	}
	dom_string_unref(name);
	return type;
}

/* library internal interface */
dom_element *svgtiny_find(struct svgtiny_parse *parse, const char *id)
{
	dom_element *element = NULL;
	dom_string *name = NULL;

	if (*id == '\0' || dom_string_create_interned((const uint8_t *) id,
			strlen(id), &name) != DOM_NO_ERR)
		return NULL;
	if (dom_document_get_element_by_id(parse->document, name, &element) !=
			DOM_NO_ERR)
		element = NULL;
	dom_string_unref(name);
	return element;
}

/* library internal interface */
bool svgtiny_get_id(struct svgtiny_text t, char id[ID_SIZE])
{
	size_t n = 0;

	t = trim(t);
	if (t.n > 4 && strncasecmp(t.s, "url(", 4) == 0) {
		t.s += 4;
		t.n -= 4;
		for (n = 0; n < t.n && t.s[n] != ')'; n++)
			;
		if (n == t.n)
			return false;
		t.n = n;
		t = trim(t);
		if (t.n > 1 && (*t.s == '"' || *t.s == '\'') &&
				t.s[t.n - 1] == *t.s) {
			t.s++;
			t.n -= 2;
		}
	}
	if (t.n < 2 || t.n > ID_SIZE || *t.s != '#')
		return false;
	memcpy(id, t.s + 1, t.n - 1);
	id[t.n - 1] = '\0';
	return true;
}

/** Get the text of an attribute, NULL if it is not there. */
static dom_string *find_attribute(dom_element *element, const char *name)
{
	static const char space[] = "http://www.w3.org/1999/xlink";
	dom_string *key = NULL, *link = NULL, *value = NULL;

	if (dom_string_create_interned((const uint8_t *) name, strlen(name),
			&key) != DOM_NO_ERR)
		return NULL;
	if (dom_element_get_attribute(element, key, &value) != DOM_NO_ERR)
		value = NULL;
	if (value == NULL && strcmp(name, "href") == 0 &&
			dom_string_create_interned((const uint8_t *) space,
			sizeof(space) - 1, &link) == DOM_NO_ERR) {
		if (dom_element_get_attribute_ns(element, link, key, &value) !=
				DOM_NO_ERR)
			value = NULL;
		dom_string_unref(link);
	}
	dom_string_unref(key);
	return value;
}

/* library internal interface */
bool svgtiny_get_attribute(dom_element *element, const char *name, char *text,
		size_t size)
{
	dom_string *value = find_attribute(element, name);
	bool found = false;

	if (value != NULL) {
		found = dom_string_byte_length(value) < size;
		if (found) {
			memcpy(text, dom_string_data(value),
					dom_string_byte_length(value));
			text[dom_string_byte_length(value)] = '\0';
		}
		dom_string_unref(value);
	}
	return found;
}

/** Skip spaces and up to one comma. */
static void skip_comma(struct svgtiny_text *t)
{
	*t = trim(*t);
	if (t->n > 0 && *t->s == ',') {
		t->s++;
		t->n--;
		*t = trim(*t);
	}
}

/** Read a number from the start of a text. */
static bool read_number(struct svgtiny_text *t, float *v)
{
	const char *end = t->s + t->n;

	*t = trim(*t);
	if (t->n == 0 || svgtiny_parse_number(t->s, &end, v) != svgtiny_OK)
		return false;
	t->n -= end - t->s;
	t->s = end;
	*v = fmaxf(-FAR, fminf(*v, FAR));
	return true;
}

/** Read a length from the start of a text. */
static bool read_length(struct svgtiny_text *t,
		const struct svgtiny_state *state, float whole, float *v)
{
	static const struct {
		char name[4];
		float pixels;
	} units[] = {
		{ "px", 1 }, { "pt", 96 / 72.f }, { "pc", 16 }, { "in", 96 },
		{ "cm", 96 / 2.54f }, { "mm", 96 / 25.4f }, { "q", 96 / 101.6f }
	};
	struct svgtiny_text unit;
	size_t i;

	if (read_number(t, v) == false)
		return false;
	if (t->n > 0 && *t->s == '%') {
		t->s++;
		t->n--;
		*v = *v * whole / 100;
		return true;
	}
	unit.s = t->s;
	for (unit.n = 0; unit.n < t->n && is_name(t->s[unit.n]); unit.n++)
		;
	if (unit.n == 0)
		return true;
	t->s += unit.n;
	t->n -= unit.n;
	for (i = 0; i < sizeof(units) / sizeof(*units); i++) {
		if (is(unit, units[i].name)) {
			*v *= units[i].pixels;
			return true;
		}
	}
	if (is(unit, "em"))
		*v *= state->font_size;
	else if (is(unit, "ex") || is(unit, "ch"))
		*v *= state->font_size / 2;
	else if (is(unit, "rem"))
		*v *= 16;
	else
		return false;
	return true;
}

/* library internal interface */
float svgtiny_length(struct svgtiny_text text,
		const struct svgtiny_state *state, float whole, float other)
{
	float v;

	if (text.s == NULL || read_length(&text, state, whole, &v) == false)
		return other;
	return v;
}

/* library internal interface */
unsigned int svgtiny_numbers(struct svgtiny_text text, float *out,
		unsigned int count)
{
	unsigned int n;

	if (text.s == NULL)
		return 0;
	for (n = 0; n < count && read_number(&text, &out[n]); n++)
		skip_comma(&text);
	return n;
}

/** Read an angle in degrees. */
static bool read_angle(struct svgtiny_text *t, bool css, float *v)
{
	struct svgtiny_text unit;

	if (read_number(t, v) == false)
		return false;
	unit.s = t->s;
	for (unit.n = 0; unit.n < t->n && is_name(t->s[unit.n]); unit.n++)
		;
	if (unit.n == 0)
		return css == false || *v == 0;
	if (css == false)
		return false;
	t->s += unit.n;
	t->n -= unit.n;
	if (is(unit, "grad"))
		*v *= 0.9f;
	else if (is(unit, "rad"))
		*v *= 180 / (float) M_PI;
	else if (is(unit, "turn"))
		*v *= 360;
	else
		return is(unit, "deg");
	return true;
}

/** Read one number of a transform function. */
static bool read_argument(struct svgtiny_text *t, bool css, char kind,
		const struct svgtiny_state *state, float whole, float *v)
{
	if (kind == 'a')
		return read_angle(t, css, v);
	if (kind == 'l' && css)
		return read_length(t, state, whole, v);
	return read_number(t, v);
}

/** Get the matrix of a transform function, false if it is wrong. */
static bool function_matrix(struct svgtiny_text name, const float *v,
		unsigned int n, bool css, float m[6])
{
	float a = v[0] * (float) M_PI / 180, c = cosf(a), s = sinf(a);
	float x, y;

	m[0] = m[3] = 1;
	m[1] = m[2] = m[4] = m[5] = 0;
	if (is(name, "matrix") && n == 6) {
		memcpy(m, v, 6 * sizeof(*m));
	} else if (is(name, "translate") && (n == 1 || n == 2)) {
		m[4] = v[0];
		m[5] = n == 2 ? v[1] : 0;
	} else if (is(name, "translatex") && css && n == 1) {
		m[4] = v[0];
	} else if (is(name, "translatey") && css && n == 1) {
		m[5] = v[0];
	} else if (is(name, "scale") && (n == 1 || n == 2)) {
		m[0] = v[0];
		m[3] = n == 2 ? v[1] : v[0];
	} else if (is(name, "scalex") && css && n == 1) {
		m[0] = v[0];
	} else if (is(name, "scaley") && css && n == 1) {
		m[3] = v[0];
	} else if (is(name, "rotate") && (n == 1 || (n == 3 && css == false))) {
		if (fmodf(v[0], 90) == 0) {
			c = roundf(c);
			s = roundf(s);
		}
		x = n == 3 ? v[1] : 0;
		y = n == 3 ? v[2] : 0;
		m[0] = m[3] = c;
		m[1] = s;
		m[2] = -s;
		m[4] = x - c * x + s * y;
		m[5] = y - s * x - c * y;
	} else if (is(name, "skewx") && n == 1) {
		m[2] = tanf(a);
	} else if (is(name, "skewy") && n == 1) {
		m[1] = tanf(a);
	} else {
		return false;
	}
	return true;
}

/* library internal interface */
bool svgtiny_parse_transform(struct svgtiny_text t, bool css,
		const struct svgtiny_state *state, const float size[2],
		float m[6])
{
	static const float same[6] = { 1, 0, 0, 1, 0, 0 };
	float all[6], one[6], v[6] = { 0 };
	struct svgtiny_text name;
	unsigned int n;
	char kind;

	memcpy(m, same, sizeof(same));
	memcpy(all, same, sizeof(same));
	if (t.s == NULL)
		return false;
	t = trim(t);
	if (css && is(t, "none"))
		return true;
	while (t.n > 0) {
		name.s = t.s;
		for (name.n = 0; name.n < t.n && is_name(t.s[name.n]);
				name.n++)
			;
		if (name.n == 0)
			return false;
		t.s += name.n;
		t.n -= name.n;
		if (css == false)
			t = trim(t);
		if (t.n == 0 || *t.s != '(')
			return false;
		t.s++;
		t.n--;
		kind = has(name, "translate") ? 'l' : has(name, "rotate") ||
				has(name, "skew") ? 'a' : 'n';
		for (n = 0; n < 6; ) {
			if (read_argument(&t, css, n > 0 && kind == 'a' ? 'n' :
					kind, state, size[has(name, "y") ||
					n == 1], &v[n]) == false)
				return false;
			n++;
			t = trim(t);
			if (t.n == 0)
				return false;
			if (*t.s == ')')
				break;
			if (*t.s == ',') {
				t.s++;
				t.n--;
				if (n == 6)
					return false;
			}
		}
		if (t.n == 0 || *t.s != ')' || function_matrix(name, v, n,
				css, one) == false)
			return false;
		t.s++;
		t.n--;
		if (css)
			t = trim(t);
		else
			skip_comma(&t);
		memcpy(m, all, sizeof(all));
		svgtiny_multiply(m, one, all);
	}
	memcpy(m, all, sizeof(all));
	return true;
}

/** Read the value of fill, stroke or stop-color. */
static void read_paint(struct svgtiny_text t, struct svgtiny_paint_value *v)
{
	struct svgtiny_paint_value new = { .kind = PAINT_NONE, .opacity = 1 };
	size_t n;

	if (t.n > 4 && strncasecmp(t.s, "url(", 4) == 0) {
		svgtiny_get_id(t, new.id);
		for (n = 0; n < t.n && t.s[n] != ')'; n++)
			;
		if (n == t.n)
			return;
		t.s += n + 1;
		t.n -= n + 1;
		t = trim(t);
	}
	if (t.n == 0 || is(t, "none")) {
		*v = new;
	} else if (is(t, "currentcolor")) {
		new.kind = PAINT_CURRENT;
		*v = new;
	} else if (svgtiny_parse_color(t.s, t.n, &new.colour, &new.opacity) ==
			svgtiny_OK) {
		new.kind = PAINT_COLOUR;
		*v = new;
	}
}

/** Read an opacity. */
static void read_opacity(struct svgtiny_text t, float *out)
{
	float v;

	if (read_number(&t, &v)) {
		if (t.n > 0 && *t.s == '%')
			v /= 100;
		*out = fmaxf(0, fminf(v, 1));
	}
}

/** Read the lengths of dashes. */
static void read_dashes(struct svgtiny_text t, struct svgtiny_state *state)
{
	float whole = hypotf(state->viewport_width, state->viewport_height) *
			(float) M_SQRT1_2, sum = 0;
	unsigned int n;

	state->dash_count = 0;
	for (n = 0; n < DASH_MAX && t.n > 0; n++) {
		if (read_length(&t, state, whole, &state->dash[n]) == false ||
				state->dash[n] < 0)
			return;
		sum += state->dash[n];
		skip_comma(&t);
	}
	if (sum > 0)
		state->dash_count = n;
}

/** Read the size of the font. */
static void read_font_size(struct svgtiny_text t, struct svgtiny_state *state)
{
	static const char words[][9] = { "xx-small", "x-small", "small",
			"medium", "large", "x-large", "xx-large" };
	static const float sizes[] = { 9, 10, 13, 16, 18, 24, 32 };
	float v;
	size_t i;

	for (i = 0; i < sizeof(sizes) / sizeof(*sizes); i++)
		if (is(t, words[i]))
			state->font_size = sizes[i];
	if (is(t, "smaller"))
		state->font_size /= 1.2f;
	else if (is(t, "larger"))
		state->font_size *= 1.2f;
	else if (read_length(&t, state, state->font_size, &v) && v >= 0)
		state->font_size = v;
}

/** Use the value of an attribute or a property. */
static void apply(enum what what, struct svgtiny_text t,
		struct svgtiny_state *state, struct svgtiny_own *own)
{
	struct svgtiny_paint_value colour = { .kind = PAINT_NONE };
	float whole, v;

	if (what < (enum what) VALUE_COUNT) {
		own->value[what] = t;
		return;
	}
	t = trim(t);
	if (t.n == 0 || is(t, "inherit") || is(t, "unset"))
		return;
	switch (what) {
	case WHAT_COLOR:
		read_paint(t, &colour);
		if (colour.kind == PAINT_COLOUR)
			state->colour = colour.colour;
		break;
	case WHAT_FILL:
		read_paint(t, &state->fill);
		break;
	case WHAT_STROKE:
		read_paint(t, &state->stroke);
		break;
	case WHAT_STROKE_WIDTH:
		whole = hypotf(state->viewport_width, state->viewport_height) *
				(float) M_SQRT1_2;
		if (read_length(&t, state, whole, &v) && v >= 0)
			state->stroke_width = v;
		break;
	case WHAT_FILL_OPACITY:
		read_opacity(t, &state->fill_opacity);
		break;
	case WHAT_STROKE_OPACITY:
		read_opacity(t, &state->stroke_opacity);
		break;
	case WHAT_FILL_RULE:
		state->fill_rule = *t.s | 32;
		break;
	case WHAT_CLIP_RULE:
		state->clip_rule = *t.s | 32;
		break;
	case WHAT_LINECAP:
		state->linecap = *t.s | 32;
		break;
	case WHAT_LINEJOIN:
		state->linejoin = *t.s | 32;
		break;
	case WHAT_MITER:
		if (read_number(&t, &v) && v >= 1)
			state->miter_limit = v;
		break;
	case WHAT_DASHES:
		read_dashes(t, state);
		break;
	case WHAT_DASH_START:
		if (read_length(&t, state, state->viewport_width, &v))
			state->dash_start = v;
		break;
	case WHAT_ANCHOR:
		state->anchor = *t.s | 32;
		break;
	case WHAT_PAINT_ORDER:
		state->stroke_first = strncasecmp(t.s, "stroke", t.n < 6 ?
				t.n : 6) == 0 || (is(t, "markers stroke") ||
				is(t, "markers stroke fill"));
		break;
	case WHAT_VISIBILITY:
		state->invisible = is(t, "visible") == false;
		break;
	case WHAT_FONT_SIZE:
		read_font_size(t, state);
		break;
	case WHAT_FONT_WEIGHT:
		state->bold = is(t, "bold") || is(t, "bolder") ||
				(read_number(&t, &v) && v >= 600);
		break;
	case WHAT_FONT_STYLE:
		state->italic = is(t, "normal") == false;
		break;
	case WHAT_FONT_FAMILY:
		state->family = has(t, "mono") || has(t, "courier") ||
				has(t, "consolas") ? svgtiny_MONOSPACE :
				(has(t, "serif") && has(t, "sans") == false) ||
				has(t, "times") || has(t, "georgia") ?
				svgtiny_SERIF : svgtiny_SANS_SERIF;
		break;
	case WHAT_DISPLAY:
		own->hidden = is(t, "none");
		break;
	case WHAT_OVERFLOW:
		own->overflows = is(t, "visible") || is(t, "auto");
		break;
	case WHAT_VECTOR_EFFECT:
		own->fixed_stroke = has(t, "non-scaling-stroke");
		break;
	case WHAT_BOX:
		own->box = is(t, "fill-box") || is(t, "content-box") ?
				BOX_FILL : is(t, "stroke-box") ||
				is(t, "border-box") ? BOX_STROKE : BOX_VIEW;
		break;
	case WHAT_OPACITY:
		read_opacity(t, &own->opacity);
		break;
	case WHAT_STOP_COLOR:
		read_paint(t, &own->stop_colour);
		break;
	case WHAT_BACKGROUND:
		read_paint(t, &own->background);
		break;
	case WHAT_STOP_OPACITY:
		read_opacity(t, &own->stop_opacity);
		break;
	case WHAT_FLOOD_COLOR:
		read_paint(t, &own->flood);
		break;
	case WHAT_FLOOD_OPACITY:
		read_opacity(t, &own->flood_opacity);
		break;
	case WHAT_LIGHT_COLOR:
		read_paint(t, &own->light);
		break;
	case WHAT_FILTER_COLORS:
		state->filter_srgb = is(t, "srgb");
		break;
	case WHAT_CLIP:
		if (svgtiny_get_id(t, own->clip) == false)
			own->clip[0] = '\0';
		own->shape = own->clip[0] != '\0' || is(t, "none") ||
				(t.n > 4 && memcmp(t.s, "url(", 4) == 0) ?
				(struct svgtiny_text) { NULL, 0 } : t;
		break;
	case WHAT_MASK:
		if (svgtiny_get_id(t, own->mask) == false)
			own->mask[0] = '\0';
		break;
	case WHAT_BLEND:
		own->blend[0] = '\0';
		if (t.n < sizeof(own->blend) && is(t, "normal") == false) {
			memcpy(own->blend, t.s, t.n);
			own->blend[t.n] = '\0';
		}
		break;
	case WHAT_ISOLATION:
		own->isolated = is(t, "isolate");
		break;
	case WHAT_MASK_MODE:
		own->mask_mode = is(t, "alpha") ? 'a' : is(t, "luminance") ?
				'l' : 0;
		break;
	case WHAT_MASK_TYPE:
		own->mask_alpha = is(t, "alpha");
		break;
	default:
		break;
	}
}

/** Use a list of properties with their values. */
static void apply_list(struct svgtiny_text t, struct svgtiny_state *state,
		struct svgtiny_own *own)
{
	struct svgtiny_text name, value;
	size_t i, start, colon;
	int depth;

	for (i = 0; i < t.n; i++) {
		start = colon = i;
		for (depth = 0; i < t.n && (t.s[i] != ';' || depth > 0); i++) {
			if (t.s[i] == '(')
				depth++;
			else if (t.s[i] == ')')
				depth--;
			else if (t.s[i] == ':' && colon == start)
				colon = i;
		}
		if (colon == start)
			continue;
		name.s = t.s + start;
		name.n = colon - start;
		value.s = t.s + colon + 1;
		value.n = i - colon - 1;
		name = trim(name);
		value = trim(value);
		if (value.n > 10 && strncasecmp(value.s + value.n - 10,
				"!important", 10) == 0) {
			value.n -= 10;
			value = trim(value);
		}
		apply(find_name(name, true), value, state, own);
	}
}

/** Tell if a name is one of the words in a text. */
static bool has_word(dom_string *words, struct svgtiny_text name)
{
	const char *s = dom_string_data(words);
	size_t n = dom_string_byte_length(words), i, start;

	for (i = 0; i < n; i++) {
		start = i;
		while (i < n && is_space(s[i]) == false)
			i++;
		if (i - start == name.n && memcmp(s + start, name.s, name.n) ==
				0)
			return true;
	}
	return false;
}

/** Tell if an element matches a part of a selector without spaces. */
static bool matches_one(dom_element *element, struct svgtiny_text t)
{
	struct svgtiny_text name;
	dom_string *value;
	char kind;
	bool ok;

	while (t.n > 0) {
		kind = is_name(*t.s) ? 'n' : *t.s;
		if (kind != 'n') {
			t.s++;
			t.n--;
		}
		if (kind == '*')
			continue;
		name.s = t.s;
		for (name.n = 0; name.n < t.n && is_name(t.s[name.n]);
				name.n++)
			;
		t.s += name.n;
		t.n -= name.n;
		if (kind == ':')
			return is(name, "root") && t.n == 0 &&
					svgtiny_element_type((dom_node *)
					element) == ELEMENT_SVG;
		if (name.n == 0 || (kind != 'n' && kind != '.' && kind != '#'))
			return false;
		value = NULL;
		if (kind == 'n')
			dom_node_get_node_name(element, &value);
		else
			value = find_attribute(element, kind == '#' ? "id" :
					"class");
		if (value == NULL)
			return false;
		ok = kind == '.' ? has_word(value, name) :
				dom_string_byte_length(value) == name.n &&
				memcmp(dom_string_data(value), name.s,
				name.n) == 0;
		dom_string_unref(value);
		if (ok == false)
			return false;
	}
	return true;
}

/** Take the last part without spaces from a selector. */
static struct svgtiny_text last_part(struct svgtiny_text *t)
{
	struct svgtiny_text last;
	size_t start = t->n;

	while (start > 0 && is_space(t->s[start - 1]) == false &&
			t->s[start - 1] != '>')
		start--;
	last.s = t->s + start;
	last.n = t->n - start;
	t->n = start;
	*t = trim(*t);
	return last;
}

/**
 * Tell if an element matches a selector. For a space the closest element that
 * matches is taken, others are not tried.
 */
static bool matches(dom_element *element, struct svgtiny_text t)
{
	dom_node *node, *above;
	struct svgtiny_text part = last_part(&t);
	bool ok = part.n > 0 && matches_one(element, part), child;

	if (ok == false || t.n == 0)
		return ok;
	node = dom_node_ref((dom_node *) element);
	while (node != NULL && t.n > 0) {
		child = t.s[t.n - 1] == '>';
		if (child) {
			t.n--;
			t = trim(t);
		}
		part = last_part(&t);
		for (ok = false; node != NULL && ok == false; ) {
			dom_node_type type = DOM_DOCUMENT_NODE;

			above = NULL;
			dom_node_get_parent_node(node, &above);
			dom_node_unref(node);
			node = above;
			if (node != NULL)
				dom_node_get_node_type(node, &type);
			ok = type == DOM_ELEMENT_NODE && part.n > 0 &&
					matches_one((dom_element *) node, part);
			if (child)
				break;
		}
		if (ok == false)
			break;
	}
	if (node != NULL)
		dom_node_unref(node);
	return ok;
}

/* library internal interface */
void svgtiny_read_style(dom_element *element, struct svgtiny_state *state,
		struct svgtiny_own *own)
{
	struct svgtiny_parse *parse = state->parse;
	struct svgtiny_text style = { NULL, 0 };
	dom_namednodemap *map = NULL;
	uint32_t i, count = 0;

	memset(own, 0, sizeof(*own));
	own->opacity = own->stop_opacity = 1;
	own->stop_colour.kind = PAINT_COLOUR;
	own->stop_colour.opacity = 1;
	own->flood = own->light = own->stop_colour;
	own->flood_opacity = 1;
	own->light.colour = svgtiny_RGB(255, 255, 255);
	if (dom_node_get_attributes(element, &map) != DOM_NO_ERR ||
			map == NULL)
		return;
	dom_namednodemap_get_length(map, &count);
	for (i = 0; i < count; i++) {
		dom_string *name = NULL, *value = NULL;
		struct svgtiny_text key, text;
		dom_attr *a = NULL;
		enum what what = WHAT_NOTHING;

		dom_namednodemap_item(map, i, (void *) &a);
		if (a == NULL)
			continue;
		dom_attr_get_name(a, &name);
		if (name != NULL) {
			key.s = dom_string_data(name);
			key.n = dom_string_byte_length(name);
			what = find_name(key, false);
			dom_string_unref(name);
		}
		if (what != WHAT_NOTHING)
			dom_attr_get_value(a, &value);
		dom_node_unref(a);
		if (value == NULL)
			continue;
		text.s = dom_string_data(value);
		text.n = dom_string_byte_length(value);
		if (what == WHAT_STYLE)
			style = text;
		else
			apply(what, text, state, own);
		if ((what == WHAT_STYLE || what < (enum what) VALUE_COUNT) &&
				own->kept_count < KEPT_MAX) {
			own->kept[own->kept_count++] = value;
		} else {
			if (what == WHAT_STYLE)
				style.n = 0;
			else if (what < (enum what) VALUE_COUNT)
				own->value[what].s = NULL;
			dom_string_unref(value);
		}
	}
	dom_namednodemap_unref(map);
	for (i = 0; i < parse->rule_count; i++)
		if (matches(element, parse->rule[i].selector))
			apply_list(parse->rule[i].body, state, own);
	if (style.n > 0)
		apply_list(style, state, own);
}

/* library internal interface */
void svgtiny_end_style(struct svgtiny_own *own)
{
	while (own->kept_count > 0)
		dom_string_unref(own->kept[--own->kept_count]);
}

/** Get how much a selector counts. */
static unsigned int weigh(struct svgtiny_text t)
{
	unsigned int ids = 0, classes = 0, types = 0;
	size_t i;

	for (i = 0; i < t.n; i++) {
		if (t.s[i] == '#')
			ids++;
		else if (t.s[i] == '.' || t.s[i] == ':' || t.s[i] == '[')
			classes++;
		else if (is_name(t.s[i]) && (i == 0 || is_space(t.s[i - 1]) ||
				t.s[i - 1] == '>'))
			types++;
	}
	return (ids > 7 ? 7 : ids) * 256 + (classes > 15 ? 15 : classes) * 16 +
			(types > 15 ? 15 : types);
}

/** Order rules by how much they count. */
static int by_weight(const void *a, const void *b)
{
	const struct svgtiny_rule *x = a, *y = b;

	return x->weight < y->weight ? -1 : x->weight > y->weight;
}

/** Add the rules for a list of selectors. */
static void add_rules(struct svgtiny_parse *parse, struct svgtiny_text list,
		struct svgtiny_text body)
{
	struct svgtiny_rule *rule;
	struct svgtiny_text one;
	size_t i, start;

	for (i = 0; i <= list.n; i++) {
		start = i;
		while (i < list.n && list.s[i] != ',')
			i++;
		one.s = list.s + start;
		one.n = i - start;
		one = trim(one);
		if (one.n == 0 || one.n > 500 ||
				parse->rule_count >= RULES_MAX)
			continue;
		rule = svgtiny_grow(parse->rule, parse->rule_count,
				sizeof(*rule));
		if (rule == NULL) {
			parse->failed = true;
			return;
		}
		parse->rule = rule;
		rule[parse->rule_count] = (struct svgtiny_rule) { one, body,
				weigh(one) << 12 | parse->rule_count };
		parse->rule_count++;
	}
}

/** Read the text of a style sheet. */
static void read_sheet(struct svgtiny_parse *parse, char *s, size_t n)
{
	struct svgtiny_text selector, body;
	size_t i, start;

	for (i = 0; i + 1 < n; i++) {
		if (s[i] != '/' || s[i + 1] != '*')
			continue;
		for (; i < n && !(s[i] == '*' && i + 1 < n && s[i + 1] == '/' &&
				i > 0); i++)
			s[i] = ' ';
		if (i < n)
			s[i] = s[i + 1] = ' ';
	}
	for (i = 0; i < n; i++) {
		start = i;
		while (i < n && s[i] != '{' && s[i] != '}' && s[i] != ';')
			i++;
		if (i >= n || s[i] != '{')
			continue;
		selector.s = s + start;
		selector.n = i - start;
		selector = trim(selector);
		if (selector.n > 0 && *selector.s == '@') {
			int depth = 0;

			if (has(selector, "@media") &&
					has(selector, "print") == false &&
					has(selector, "dark") == false)
				continue;
			for (; i < n; i++) {
				if (s[i] == '{')
					depth++;
				else if (s[i] == '}' && --depth == 0)
					break;
			}
			continue;
		}
		start = i + 1;
		while (i < n && s[i] != '}')
			i++;
		body.s = s + start;
		body.n = i - start;
		add_rules(parse, selector, body);
	}
}

/** Read the style elements in a node, a few levels deep. */
static void find_sheets(struct svgtiny_parse *parse, dom_node *node,
		unsigned int depth)
{
	dom_node *child = NULL, *next;
	enum svgtiny_element type;

	if (depth > DEPTH_MAX)
		return;
	dom_node_get_first_child(node, &child);
	while (child != NULL) {
		type = svgtiny_element_type(child);
		if (type == ELEMENT_STYLE && parse->sheet_count < KEPT_MAX) {
			dom_string *text = NULL;
			char *copy;
			size_t n;

			dom_node_get_text_content(child, &text);
			if (text != NULL) {
				n = dom_string_byte_length(text);
				copy = malloc(n + 1);
				if (copy != NULL) {
					memcpy(copy, dom_string_data(text), n);
					parse->sheet[parse->sheet_count++] =
							copy;
					read_sheet(parse, copy, n);
				}
				dom_string_unref(text);
			}
		} else if (type != ELEMENT_STYLE) {
			find_sheets(parse, child, depth + 1);
		}
		next = NULL;
		dom_node_get_next_sibling(child, &next);
		dom_node_unref(child);
		child = next;
	}
}

/* library internal interface */
void svgtiny_read_sheets(struct svgtiny_parse *parse, dom_node *root)
{
	find_sheets(parse, root, 0);
	if (parse->rule_count > 1)
		qsort(parse->rule, parse->rule_count, sizeof(*parse->rule),
				by_weight);
}

/* library internal interface */
void svgtiny_free_sheets(struct svgtiny_parse *parse)
{
	while (parse->sheet_count > 0)
		free(parse->sheet[--parse->sheet_count]);
	free(parse->rule);
	parse->rule = NULL;
	parse->rule_count = 0;
}

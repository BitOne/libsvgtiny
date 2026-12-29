/*
 * This file is part of Libsvgtiny
 * Licensed under the MIT License,
 *                http://opensource.org/licenses/mit-license.php
 */

/**
 * \file
 * Gradients and patterns.
 */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "svgtiny_internal.h"

/** Most elements that take what they miss from each other */
#define CHAIN_MAX 8
/** Most stops in a gradient */
#define STOPS_MAX 256
/** Most patterns, clips and masks inside each other */
#define SERVERS_MAX 4
/** Number of paints in which an equal one is looked for */
#define LOOK_BACK 32

/** Element of a gradient or a pattern with those it refers to */
struct chain {
	dom_element *element[CHAIN_MAX];
	enum svgtiny_element type;
	unsigned int count;
};

/** Find the elements that a gradient or a pattern is made of. */
static bool start_chain(struct chain *chain, struct svgtiny_parse *parse,
		const char *id)
{
	char next[ID_SIZE], text[ID_SIZE + 8];
	enum svgtiny_element type;
	dom_element *e;

	chain->count = 0;
	chain->type = ELEMENT_NONE;
	strcpy(next, id);
	while (chain->count < CHAIN_MAX) {
		struct svgtiny_text href = { text, 0 };

		e = svgtiny_find(parse, next);
		if (e == NULL)
			break;
		type = svgtiny_element_type((dom_node *) e);
		if (chain->count == 0)
			chain->type = type;
		if ((type != ELEMENT_LINEAR && type != ELEMENT_RADIAL &&
				type != ELEMENT_PATTERN) ||
				(type == ELEMENT_PATTERN) !=
				(chain->type == ELEMENT_PATTERN)) {
			dom_node_unref(e);
			break;
		}
		chain->element[chain->count++] = e;
		if (svgtiny_get_attribute(e, "href", text, sizeof(text)) ==
				false)
			break;
		href.n = strlen(text);
		if (svgtiny_get_id(href, next) == false)
			break;
	}
	return chain->count > 0;
}

/** Let go of the elements in a chain. */
static void end_chain(struct chain *chain)
{
	while (chain->count > 0)
		dom_node_unref(chain->element[--chain->count]);
}

/** Get an attribute from the first element in a chain that has it. */
static bool chain_attribute(const struct chain *chain, const char *name,
		char *text, size_t size)
{
	unsigned int i;

	for (i = 0; i < chain->count; i++)
		if (svgtiny_get_attribute(chain->element[i], name, text, size))
			return true;
	return false;
}

/** Tell if an attribute is a word, or get the usual value. */
static bool chain_word(const struct chain *chain, const char *name,
		const char *word, bool usual)
{
	char text[32];

	if (chain_attribute(chain, name, text, sizeof(text)) == false)
		return usual;
	return strcmp(text, word) == 0;
}

/** Get a length from the first element in a chain that has it. */
static float chain_length(const struct chain *chain, const char *name,
		const struct svgtiny_state *state, float whole, float other)
{
	char text[64];
	struct svgtiny_text t = { text, 0 };

	if (chain_attribute(chain, name, text, sizeof(text)) == false)
		return other;
	t.n = strlen(text);
	return svgtiny_length(t, state, whole, other);
}

/** Read the stops of the first element in a chain that has any. */
static bool read_stops(const struct chain *chain, struct svgtiny_parse *parse,
		struct svgtiny_paint *paint)
{
	struct svgtiny_state start, state;
	struct svgtiny_own own;
	dom_node *child, *next;
	unsigned int i;

	for (i = 0; i < chain->count && paint->stop_count == 0; i++) {
		child = NULL;
		dom_node_get_first_child(chain->element[i], &child);
		if (child != NULL)
			svgtiny_inherit_state(&start, chain->element[i],
					parse);
		while (child != NULL) {
			struct svgtiny_stop *stop = NULL;

			if (paint->stop_count < STOPS_MAX &&
					svgtiny_element_type(child) ==
					ELEMENT_STOP)
				stop = svgtiny_grow(paint->stop,
						paint->stop_count,
						sizeof(*stop));
			if (stop != NULL) {
				char text[64] = "";
				struct svgtiny_text t = { text, 0 };
				float last = 0;

				paint->stop = stop;
				state = start;
				svgtiny_read_style((dom_element *) child,
						&state, &own);
				svgtiny_get_attribute((dom_element *) child,
						"offset", text, sizeof(text));
				t.n = strlen(text);
				if (paint->stop_count > 0)
					last = stop[paint->stop_count - 1].
							offset;
				stop += paint->stop_count++;
				stop->offset = fmaxf(last, fminf(1,
						svgtiny_length(t, &state, 1,
						0)));
				stop->color = own.stop_colour.kind ==
						PAINT_CURRENT ? state.colour :
						own.stop_colour.colour;
				stop->opacity = own.stop_opacity *
						own.stop_colour.opacity;
				svgtiny_end_style(&own);
			}
			next = NULL;
			dom_node_get_next_sibling(child, &next);
			dom_node_unref(child);
			child = next;
		}
	}
	return paint->stop_count > 0;
}

/** Read the places and the stops of a gradient. */
static bool read_gradient(const struct chain *chain,
		const struct svgtiny_state *state, bool boxed,
		struct svgtiny_paint *paint)
{
	float w = boxed ? 1 : state->viewport_width;
	float h = boxed ? 1 : state->viewport_height;
	float d = hypotf(w, h) * (float) M_SQRT1_2, far;
	struct svgtiny_stop end;

	if (read_stops(chain, state->parse, paint) == false)
		return false;
	paint->spread = chain_word(chain, "spreadMethod", "reflect", false) ?
			1 : chain_word(chain, "spreadMethod", "repeat", false) ?
			2 : 0;
	if (chain->type == ELEMENT_LINEAR) {
		paint->type = svgtiny_PAINT_LINEAR;
		paint->x1 = chain_length(chain, "x1", state, w, 0);
		paint->y1 = chain_length(chain, "y1", state, h, 0);
		paint->x2 = chain_length(chain, "x2", state, w, w);
		paint->y2 = chain_length(chain, "y2", state, h, 0);
		if (paint->x1 == paint->x2 && paint->y1 == paint->y2)
			paint->stop[0] = paint->stop[--paint->stop_count];
	} else {
		paint->type = svgtiny_PAINT_RADIAL;
		paint->x1 = chain_length(chain, "cx", state, w, w / 2);
		paint->y1 = chain_length(chain, "cy", state, h, h / 2);
		paint->r = chain_length(chain, "r", state, d, d / 2);
		paint->x2 = chain_length(chain, "fx", state, w, paint->x1);
		paint->y2 = chain_length(chain, "fy", state, h, paint->y1);
		paint->focus_r = fmaxf(0, chain_length(chain, "fr", state, d,
				0));
		if (paint->r < 0)
			return false;
		far = hypotf(paint->x2 - paint->x1, paint->y2 - paint->y1);
		if (far > paint->r * 0.999f && far > 0) {
			paint->x2 = paint->x1 + (paint->x2 - paint->x1) *
					paint->r * 0.999f / far;
			paint->y2 = paint->y1 + (paint->y2 - paint->y1) *
					paint->r * 0.999f / far;
		}
		if (paint->r <= paint->focus_r) {
			end = paint->stop[paint->stop_count - 1];
			paint->stop[0] = end;
			paint->stop_count = 1;
		}
	}
	if (paint->x1 == paint->x2 && paint->y1 == paint->y2 &&
			paint->type == svgtiny_PAINT_LINEAR)
		paint->stop_count = 1;
	return true;
}

/** Tell if an element has an element in it. */
static bool has_elements(dom_element *element)
{
	dom_node *child = NULL, *next;
	dom_node_type type = DOM_TEXT_NODE;

	dom_node_get_first_child(element, &child);
	while (child != NULL && type != DOM_ELEMENT_NODE) {
		dom_node_get_node_type(child, &type);
		next = NULL;
		dom_node_get_next_sibling(child, &next);
		dom_node_unref(child);
		child = next;
	}
	if (child != NULL)
		dom_node_unref(child);
	return type == DOM_ELEMENT_NODE;
}

/** Make the tile of a pattern. */
static bool read_pattern(const struct chain *chain,
		const struct svgtiny_state *state, bool boxed,
		const float box[4], struct svgtiny_paint *paint, float *x,
		float *y)
{
	struct svgtiny_parse *parse = state->parse;
	struct svgtiny_diagram *outer = parse->diagram;
	float w = boxed ? 1 : state->viewport_width;
	float h = boxed ? 1 : state->viewport_height;
	float fit[6], inner[2];
	struct svgtiny_state in;
	struct svgtiny_own own;
	char view[128], ratio[64];
	unsigned int i;

	paint->type = svgtiny_PAINT_PATTERN;
	*x = chain_length(chain, "x", state, w, 0);
	*y = chain_length(chain, "y", state, h, 0);
	paint->width = chain_length(chain, "width", state, w, 0);
	paint->height = chain_length(chain, "height", state, h, 0);
	if (boxed) {
		*x = box[0] + *x * box[2];
		*y = box[1] + *y * box[3];
		paint->width *= box[2];
		paint->height *= box[3];
	}
	if (!(paint->width > 0 && paint->height > 0))
		return false;
	for (i = 0; i < chain->count && has_elements(chain->element[i]) ==
			false; i++)
		;
	if (i == chain->count || parse->servers >= SERVERS_MAX)
		return false;
	paint->tile = svgtiny_create();
	if (paint->tile == NULL) {
		parse->failed = true;
		return false;
	}
	paint->tile->width = ceilf(fminf(paint->width, 1e6f));
	paint->tile->height = ceilf(fminf(paint->height, 1e6f));

	svgtiny_inherit_state(&in, chain->element[i], parse);
	in.depth = state->depth + 1;
	in.viewport_width = state->viewport_width;
	in.viewport_height = state->viewport_height;
	if (chain_attribute(chain, "viewBox", view, sizeof(view))) {
		memset(&own, 0, sizeof(own));
		own.value[VALUE_VIEW_BOX].s = view;
		own.value[VALUE_VIEW_BOX].n = strlen(view);
		if (chain_attribute(chain, "preserveAspectRatio", ratio,
				sizeof(ratio))) {
			own.value[VALUE_RATIO].s = ratio;
			own.value[VALUE_RATIO].n = strlen(ratio);
		}
		svgtiny_fit_box(&own, paint->width, paint->height, fit,
				&inner[0], &inner[1]);
		memcpy(in.ctm, fit, sizeof(fit));
		in.viewport_width = inner[0];
		in.viewport_height = inner[1];
	} else {
		in.ctm[4] = -*x;
		in.ctm[5] = -*y;
		if (chain_word(chain, "patternContentUnits",
				"objectBoundingBox", false)) {
			in.ctm[0] = box[2];
			in.ctm[3] = box[3];
			in.ctm[4] += box[0];
			in.ctm[5] += box[1];
		}
	}
	parse->diagram = paint->tile;
	parse->servers++;
	svgtiny_draw_children(chain->element[i], &in);
	parse->servers--;
	parse->diagram = outer;
	return paint->tile->shape_count > 0;
}

/** Free what a paint holds. */
static void drop_paint(struct svgtiny_paint *paint)
{
	free(paint->stop);
	if (paint->tile != NULL)
		svgtiny_free(paint->tile);
}

/** Find an equal paint that was made for another shape. */
static int find_paint(const struct svgtiny_diagram *d, const void *server,
		const float box[4])
{
	unsigned int i;

	for (i = d->paint_count; i > 0 && i + LOOK_BACK > d->paint_count; i--)
		if (d->paint[i - 1].server == server && memcmp(
				d->paint[i - 1].box, box, 4 * sizeof(*box)) ==
				0)
			return i - 1;
	return svgtiny_NONE;
}

/**
 * Make the paint for a shape.
 *
 * \param state       style of the shape
 * \param id          name of the gradient or pattern
 * \param p           path of the shape
 * \param n           length of the path
 * \param to_diagram  matrix that was applied to the path, or NULL
 * \param colour      the colour if there is no such paint, updated if one
 *                    colour is enough
 * \param opacity     updated with the colour
 * \return place in the list of paints, or svgtiny_NONE for the colour
 */
int svgtiny_make_paint(const struct svgtiny_state *state, const char *id,
		const float *p, unsigned int n, const float *to_diagram,
		svgtiny_colour *colour, float *opacity)
{
	static const float same[6] = { 1, 0, 0, 1, 0, 0 };
	struct svgtiny_diagram *d = state->parse->diagram;
	struct svgtiny_paint paint, *list;
	const char *units, *transform;
	float box[4] = { 0, 0, 0, 0 }, m[6], x = 0, y = 0;
	struct chain chain;
	bool boxed, content, ok;
	const void *server;
	char text[256];
	int found;

	if (start_chain(&chain, state->parse, id) == false)
		return svgtiny_NONE;
	*colour = svgtiny_TRANSPARENT;
	units = chain.type == ELEMENT_PATTERN ? "patternUnits" :
			"gradientUnits";
	transform = chain.type == ELEMENT_PATTERN ? "patternTransform" :
			"gradientTransform";
	boxed = chain_word(&chain, units, "userSpaceOnUse", false) == false;
	content = chain.type == ELEMENT_PATTERN && chain_word(&chain,
			"patternContentUnits", "objectBoundingBox", false);
	if (boxed || content) {
		svgtiny_path_box(p, n, same, box);
		box[2] -= box[0];
		box[3] -= box[1];
		if (!(box[2] > 0 && box[3] > 0)) {
			end_chain(&chain);
			return svgtiny_NONE;
		}
	}
	server = to_diagram == NULL ? chain.element[0] : NULL;
	found = server == NULL ? svgtiny_NONE : find_paint(d, server, box);
	if (found != svgtiny_NONE) {
		end_chain(&chain);
		return found;
	}

	memset(&paint, 0, sizeof(paint));
	paint.server = server;
	memcpy(paint.box, box, sizeof(box));
	if (chain.type == ELEMENT_PATTERN)
		ok = read_pattern(&chain, state, boxed, box, &paint, &x, &y);
	else
		ok = read_gradient(&chain, state, boxed, &paint);
	if (ok && paint.type != svgtiny_PAINT_PATTERN && paint.stop_count ==
			1) {
		*colour = paint.stop[0].color;
		*opacity = paint.stop[0].opacity;
		ok = false;
	}
	memcpy(paint.matrix, same, sizeof(same));
	if (ok && chain_attribute(&chain, transform, text, sizeof(text))) {
		float size[2] = { state->viewport_width,
				state->viewport_height };
		struct svgtiny_text t = { text, strlen(text) };

		if (svgtiny_parse_transform(t, false, state, size, m) ||
				svgtiny_parse_transform(t, true, state, size,
				m))
			memcpy(paint.matrix, m, sizeof(m));
	}
	end_chain(&chain);
	list = ok ? svgtiny_grow(d->paint, d->paint_count, sizeof(*list)) :
			NULL;
	if (list == NULL) {
		state->parse->failed |= ok;
		drop_paint(&paint);
		return svgtiny_NONE;
	}
	if (paint.type == svgtiny_PAINT_PATTERN) {
		float place[6] = { 1, 0, 0, 1, x, y };

		svgtiny_multiply(paint.matrix, place, m);
		memcpy(paint.matrix, m, sizeof(m));
	} else if (boxed) {
		float place[6] = { box[2], 0, 0, box[3], box[0], box[1] };

		svgtiny_multiply(place, paint.matrix, m);
		memcpy(paint.matrix, m, sizeof(m));
	}
	if (to_diagram != NULL) {
		svgtiny_multiply(to_diagram, paint.matrix, m);
		memcpy(paint.matrix, m, sizeof(m));
	}
	d->paint = list;
	list[d->paint_count] = paint;
	return d->paint_count++;
}

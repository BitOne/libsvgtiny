/*
 * This file is part of Libsvgtiny
 * Licensed under the MIT License,
 *                http://opensource.org/licenses/mit-license.php
 * Copyright 2008-2009 James Bursa <james@semichrome.net>
 * Copyright 2012 Daniel Silverstone <dsilvers@netsurf-browser.org>
 * Copyright 2024 Vincent Sanders <vince@netsurf-browser.org>
 */

/**
 * \file
 * Shapes, groups and places of an SVG drawing.
 */

#include <assert.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <dom/bindings/xml/xmlparser.h>

#include "svgtiny_internal.h"

/** Distance of the control points of a quarter of a circle */
#define KAPPA 0.5522847498f
/** Length of the path of a rectangle */
#define RECT_LENGTH 13
/** Most characters in one text */
#define TEXT_MAX 4000

static const float same[6] = { 1, 0, 0, 1, 0, 0 };

/** Text that is put together from the parts of an element */
struct run {
	bool started;		/**< Something was drawn already */
	bool space;		/**< A space comes before the next letter */
};

static void draw_element(dom_element *element,
		const struct svgtiny_state *outer, dom_element *user);

/* library internal interface */
void svgtiny_multiply(const float a[6], const float b[6], float out[6])
{
	out[0] = a[0] * b[0] + a[2] * b[1];
	out[1] = a[1] * b[0] + a[3] * b[1];
	out[2] = a[0] * b[2] + a[2] * b[3];
	out[3] = a[1] * b[2] + a[3] * b[3];
	out[4] = a[0] * b[4] + a[2] * b[5] + a[4];
	out[5] = a[1] * b[4] + a[3] * b[5] + a[5];
}

/* library internal interface */
void svgtiny_apply(const float m[6], float *x, float *y)
{
	float old = *x;

	*x = m[0] * old + m[2] * *y + m[4];
	*y = m[1] * old + m[3] * *y + m[5];
}

/** Move a matrix to a place in its own space. */
static void translate(float m[6], float x, float y)
{
	svgtiny_apply(m, &x, &y);
	m[4] = x;
	m[5] = y;
}

/** Tell if a matrix can be used for drawing. */
static bool is_usable(const float m[6])
{
	float d = m[0] * m[3] - m[1] * m[2];

	return isfinite(m[4] + m[5]) && isfinite(d) && fabsf(d) > 1e-20f;
}

/** Get how much a matrix enlarges. */
static float scale_of(const float m[6])
{
	return sqrtf(fabsf(m[0] * m[3] - m[1] * m[2]));
}

/**
 * Get a list with room for one more element.
 *
 * \param list   the list, or NULL
 * \param count  number of elements in it
 * \param size   size of an element
 * \return the list, or NULL without memory: the old one is still there then
 */
void *svgtiny_grow(void *list, unsigned int count, size_t size)
{
	if (count == 0)
		return realloc(list, 4 * size);
	if (count < 4 || (count & (count - 1)) != 0)
		return list;
	return realloc(list, 2 * count * size);
}

/** Apply a matrix to a path. */
static void transform_path(float *p, unsigned int n, const float m[6])
{
	unsigned int i, k;

	for (i = 0; i < n; ) {
		int op = p[i++];

		k = op == svgtiny_PATH_BEZIER ? 3 :
				op == svgtiny_PATH_CLOSE ? 0 : 1;
		for (; k > 0 && i + 1 < n; k--, i += 2)
			svgtiny_apply(m, &p[i], &p[i + 1]);
	}
}

/** Add a point to a box. */
static void add_point(float box[4], float x, float y)
{
	box[0] = fminf(box[0], x);
	box[1] = fminf(box[1], y);
	box[2] = fmaxf(box[2], x);
	box[3] = fmaxf(box[3], y);
}

/** Add the points where a curve turns to a box. */
static void add_curve(float box[4], const float v[8])
{
	int axis, k;

	for (axis = 0; axis < 2; axis++) {
		float a = v[axis], b = v[axis + 2], c = v[axis + 4];
		float d = v[axis + 6], t[2];
		float q = d - a + 3 * (b - c), h = 2 * (a - 2 * b + c);
		float l = b - a, root = h * h - 4 * q * l;

		if (root < 0)
			continue;
		root = sqrtf(root);
		if (fabsf(q) < 1e-6f * (fabsf(h) + fabsf(l))) {
			t[0] = t[1] = h != 0 ? -l / h : -1;
		} else {
			t[0] = (-h + root) / (2 * q);
			t[1] = (-h - root) / (2 * q);
		}
		for (k = 0; k < 2; k++) {
			float s = t[k], r = 1 - s, value;

			if (!(s > 0 && s < 1))
				continue;
			value = r * r * r * a + 3 * r * r * s * b +
					3 * r * s * s * c + s * s * s * d;
			box[axis] = fminf(box[axis], value);
			box[axis + 2] = fmaxf(box[axis + 2], value);
		}
	}
}

/**
 * Find the box around a path.
 *
 * \param p    the path
 * \param n    its length
 * \param m    matrix that is applied first
 * \param box  updated with left, top, right and bottom. Left is more than
 *             right if there are no points
 */
void svgtiny_path_box(const float *p, unsigned int n, const float m[6],
		float box[4])
{
	float v[8] = { 0 };
	unsigned int i, k, points;

	box[0] = box[1] = INFINITY;
	box[2] = box[3] = -INFINITY;
	for (i = 0; i < n; ) {
		int op = p[i++];

		points = op == svgtiny_PATH_BEZIER ? 3 :
				op == svgtiny_PATH_CLOSE ? 0 : 1;
		if (points == 0 || i + 2 * points > n)
			continue;
		for (k = 0; k < points; k++, i += 2) {
			v[2 * k + 2] = p[i];
			v[2 * k + 3] = p[i + 1];
			svgtiny_apply(m, &v[2 * k + 2], &v[2 * k + 3]);
		}
		add_point(box, v[2 * points], v[2 * points + 1]);
		if (points == 3)
			add_curve(box, v);
		v[0] = v[2 * points];
		v[1] = v[2 * points + 1];
	}
}

/** Get the values that a document starts with. */
void svgtiny_start_state(struct svgtiny_state *state,
		struct svgtiny_parse *parse)
{
	memset(state, 0, sizeof(*state));
	state->parse = parse;
	memcpy(state->ctm, same, sizeof(same));
	state->clip = svgtiny_NONE;
	state->fill.kind = PAINT_COLOUR;
	state->fill.opacity = state->stroke.opacity = 1;
	state->stroke_width = state->fill_opacity = state->stroke_opacity = 1;
	state->miter_limit = 4;
	state->font_size = 16;
	state->fill_rule = state->clip_rule = 'n';
	state->linecap = 'b';
	state->linejoin = 'm';
	state->anchor = 's';
}

/** Read the style of an element and all it is in. */
static void inherit(struct svgtiny_state *state, dom_element *element,
		struct svgtiny_parse *parse, unsigned int depth)
{
	dom_node_type type = DOM_DOCUMENT_NODE;
	dom_node *parent = NULL;
	struct svgtiny_own own;

	if (depth < DEPTH_MAX)
		dom_node_get_parent_node(element, &parent);
	if (parent != NULL)
		dom_node_get_node_type(parent, &type);
	if (type == DOM_ELEMENT_NODE)
		inherit(state, (dom_element *) parent, parse, depth + 1);
	else
		svgtiny_start_state(state, parse);
	if (parent != NULL)
		dom_node_unref(parent);
	svgtiny_read_style(element, state, &own);
	svgtiny_end_style(&own);
}

/**
 * Get the style for the children of an element that is not drawn where it is.
 *
 * \param state    set to the style, the place is the one of the document
 * \param element  the element
 * \param parse    what is known about the document
 */
void svgtiny_inherit_state(struct svgtiny_state *state, dom_element *element,
		struct svgtiny_parse *parse)
{
	inherit(state, element, parse, 0);
}

/** Get the start of the space that is left for a word like Mid. */
static float align(const char *word, float space)
{
	return strncmp(word, "Mid", 3) == 0 ? space / 2 :
			strncmp(word, "Max", 3) == 0 ? space : 0;
}

/**
 * Fit the view box of an element in a rectangle.
 *
 * \param own           the element
 * \param width         size of the rectangle
 * \param height        size of the rectangle
 * \param m             set to the matrix from the view box to the rectangle,
 *                      only zeros if nothing can be seen
 * \param inner_width   set to the size of the view box
 * \param inner_height  set to the size of the view box
 */
void svgtiny_fit_box(const struct svgtiny_own *own, float width, float height,
		float m[6], float *inner_width, float *inner_height)
{
	const struct svgtiny_text *ratio = &own->value[VALUE_RATIO];
	char text[64] = "xMidYMid";
	const char *place = text;
	float box[4], sx, sy;

	memcpy(m, same, sizeof(same));
	*inner_width = width;
	*inner_height = height;
	if (svgtiny_numbers(own->value[VALUE_VIEW_BOX], box, 4) != 4)
		return;
	if (!(box[2] > 0 && box[3] > 0 && width > 0 && height > 0)) {
		memset(m, 0, sizeof(same));
		return;
	}
	if (ratio->s != NULL && ratio->n < sizeof(text)) {
		memcpy(text, ratio->s, ratio->n);
		text[ratio->n] = '\0';
	}
	place += strspn(place, " \t\r\n");
	*inner_width = box[2];
	*inner_height = box[3];
	sx = width / box[2];
	sy = height / box[3];
	if (strncmp(place, "none", 4) != 0) {
		bool slice = strstr(place, "slice") != NULL;
		float one = (sx < sy) == slice ? sy : sx;

		if (strlen(place) < 8)
			place = "xMidYMid";
		m[4] = align(place + 1, width - box[2] * one);
		m[5] = align(place + 5, height - box[3] * one);
		sx = sy = one;
	}
	m[0] = sx;
	m[3] = sy;
	m[4] -= box[0] * sx;
	m[5] -= box[1] * sy;
}

/** Add an empty shape to the drawing, NULL without memory. */
static struct svgtiny_shape *add_shape(struct svgtiny_parse *parse)
{
	struct svgtiny_diagram *d = parse->diagram;
	struct svgtiny_shape *shape;

	shape = svgtiny_grow(d->shape, d->shape_count, sizeof(*shape));
	if (shape == NULL) {
		parse->failed = true;
		return NULL;
	}
	d->shape = shape;
	shape += d->shape_count++;
	memset(shape, 0, sizeof(*shape));
	memcpy(shape->matrix, same, sizeof(same));
	shape->fill = shape->stroke = svgtiny_TRANSPARENT;
	shape->fill_paint = shape->stroke_paint = svgtiny_NONE;
	shape->clip = svgtiny_NONE;
	shape->fill_opacity = shape->stroke_opacity = 1;
	shape->group_opacity = 1;
	return shape;
}

/** Add a clip that takes over a list of paths, svgtiny_NONE if it fails. */
static int add_clip(struct svgtiny_parse *parse, int outer,
		struct svgtiny_clip_path *part, unsigned int count)
{
	struct svgtiny_diagram *d = parse->diagram;
	struct svgtiny_clip *clip;
	unsigned int i;

	clip = svgtiny_grow(d->clip, d->clip_count, sizeof(*clip));
	if (clip == NULL) {
		parse->failed = true;
		for (i = 0; i < count; i++)
			free(part[i].path);
		free(part);
		return svgtiny_NONE;
	}
	d->clip = clip;
	clip[d->clip_count] = (struct svgtiny_clip) { outer, part, count };
	return d->clip_count++;
}

/** Make the path of a rectangle. */
static float *rect_path(float x, float y, float w, float h)
{
	const float all[RECT_LENGTH] = { svgtiny_PATH_MOVE, x, y,
			svgtiny_PATH_LINE, x + w, y, svgtiny_PATH_LINE, x + w,
			y + h, svgtiny_PATH_LINE, x, y + h,
			svgtiny_PATH_CLOSE };
	float *p = malloc(sizeof(all));

	if (p != NULL)
		memcpy(p, all, sizeof(all));
	return p;
}

/** Hide what is outside of a rectangle. */
static void clip_rect(struct svgtiny_state *state, float w, float h)
{
	struct svgtiny_clip_path *part;

	if (state->parse->clipping || state->parse->measuring)
		return;
	part = calloc(1, sizeof(*part));
	if (part != NULL)
		part->path = rect_path(0, 0, w, h);
	if (part == NULL || part->path == NULL) {
		free(part);
		state->parse->failed = true;
		return;
	}
	part->path_length = RECT_LENGTH;
	transform_path(part->path, RECT_LENGTH, state->ctm);
	state->clip = add_clip(state->parse, state->clip, part, 1);
}

/** Tell if a clip is a straight rectangle around a box. */
static bool is_around(const struct svgtiny_clip *clip, const float box[4])
{
	const float *p;
	float around[4], slack;

	if (clip->part_count != 1 || clip->part[0].path_length != RECT_LENGTH)
		return false;
	p = clip->part[0].path;
	if (p[3] != svgtiny_PATH_LINE || p[6] != svgtiny_PATH_LINE ||
			p[9] != svgtiny_PATH_LINE ||
			p[12] != svgtiny_PATH_CLOSE ||
			!((p[1] == p[10] && p[2] == p[5] && p[4] == p[7] &&
			p[8] == p[11]) || (p[1] == p[4] && p[5] == p[8] &&
			p[7] == p[10] && p[11] == p[2])))
		return false;
	svgtiny_path_box(p, RECT_LENGTH, same, around);
	slack = (around[2] - around[0] + around[3] - around[1]) * 1e-4f;
	return box[0] >= around[0] - slack && box[1] >= around[1] - slack &&
			box[2] <= around[2] + slack &&
			box[3] <= around[3] + slack;
}

/** Leave out clips that do not hide anything of a shape. */
static int needed_clip(const struct svgtiny_diagram *d, int clip,
		const struct svgtiny_shape *shape)
{
	float box[4], far;

	if (clip == svgtiny_NONE)
		return clip;
	svgtiny_path_box(shape->path, shape->path_length, shape->matrix, box);
	if (shape->stroke != svgtiny_TRANSPARENT ||
			shape->stroke_paint != svgtiny_NONE) {
		far = shape->stroke_width / 2 * hypotf(hypotf(shape->matrix[0],
				shape->matrix[1]), hypotf(shape->matrix[2],
				shape->matrix[3]));
		if (shape->round_join == 0 && shape->bevel_join == 0)
			far *= shape->miter_limit;
		box[0] -= far;
		box[1] -= far;
		box[2] += far;
		box[3] += far;
	}
	while (clip != svgtiny_NONE && is_around(&d->clip[clip], box))
		clip = d->clip[clip].outer;
	return clip;
}

/** Tell if a paint can be seen. */
static bool is_seen(const struct svgtiny_paint_value *v)
{
	return v->kind != PAINT_NONE || v->id[0] != '\0';
}

/** Find the colour or the paint for a fill or a stroke. */
static int find_colour(const struct svgtiny_state *state,
		const struct svgtiny_paint_value *v, const float *p,
		unsigned int n, const float *to_diagram, svgtiny_colour *colour,
		float *opacity)
{
	float one = 1;
	int paint = svgtiny_NONE;

	*colour = svgtiny_TRANSPARENT;
	if (v->kind == PAINT_COLOUR) {
		*colour = v->colour;
		one = v->opacity;
	} else if (v->kind == PAINT_CURRENT) {
		*colour = state->colour;
	}
	if (v->id[0] != '\0')
		paint = svgtiny_make_paint(state, v->id, p, n, to_diagram,
				colour, &one);
	*opacity *= one;
	return paint;
}

/** Set how a shape is stroked. */
static void set_stroke(struct svgtiny_shape *shape,
		const struct svgtiny_state *state)
{
	shape->stroke_width = state->stroke_width;
	shape->round_end = state->linecap == 'r';
	shape->square_end = state->linecap == 's';
	shape->round_join = state->linejoin == 'r';
	shape->bevel_join = state->linejoin == 'b';
	shape->miter_limit = state->miter_limit;
	if (state->dash_count == 0)
		return;
	shape->dash = malloc(state->dash_count * sizeof(*shape->dash));
	if (shape->dash == NULL) {
		state->parse->failed = true;
		return;
	}
	memcpy(shape->dash, state->dash, state->dash_count *
			sizeof(*shape->dash));
	shape->dash_count = state->dash_count;
	shape->dash_start = state->dash_start;
}

/** Add a path with a fill, a stroke or both. */
static void emit_path(const struct svgtiny_state *state, float *p,
		unsigned int n, bool fill, bool stroke, bool fixed)
{
	const float *to_diagram = fixed ? state->ctm : NULL;
	svgtiny_colour colour[2] = { svgtiny_TRANSPARENT,
			svgtiny_TRANSPARENT };
	int paint[2] = { svgtiny_NONE, svgtiny_NONE };
	float opacity[2] = { state->fill_opacity, state->stroke_opacity };
	struct svgtiny_shape *shape;

	if (fill)
		paint[0] = find_colour(state, &state->fill, p, n, to_diagram,
				&colour[0], &opacity[0]);
	if (stroke)
		paint[1] = find_colour(state, &state->stroke, p, n, to_diagram,
				&colour[1], &opacity[1]);
	if (state->parse->measuring == false && state->parse->clipping ==
			false && paint[0] == svgtiny_NONE && paint[1] ==
			svgtiny_NONE && colour[0] == svgtiny_TRANSPARENT &&
			colour[1] == svgtiny_TRANSPARENT) {
		free(p);
		return;
	}
	shape = add_shape(state->parse);
	if (shape == NULL) {
		free(p);
		return;
	}
	shape->path = p;
	shape->path_length = n;
	shape->fill = colour[0];
	shape->stroke = colour[1];
	shape->fill_paint = paint[0];
	shape->stroke_paint = paint[1];
	shape->fill_opacity = opacity[0];
	shape->stroke_opacity = opacity[1];
	shape->even_odd = state->parse->clipping ? state->clip_rule == 'e' :
			state->fill_rule == 'e';
	if (stroke || state->parse->measuring)
		set_stroke(shape, state);
	if (fixed)
		transform_path(p, n, state->ctm);
	else
		memcpy(shape->matrix, state->ctm, sizeof(shape->matrix));
	shape->clip = needed_clip(state->parse->diagram, state->clip, shape);
}

/** Draw a path with the style of its element. The path is freed. */
static void draw_path(const struct svgtiny_state *state, float *p,
		unsigned int n, bool fixed)
{
	struct svgtiny_parse *parse = state->parse;
	bool fill = is_seen(&state->fill) && state->fill_opacity > 0;
	bool stroke = is_seen(&state->stroke) && state->stroke_opacity > 0 &&
			state->stroke_width > 0;
	float *copy;

	if (is_usable(state->ctm) == false || (state->invisible &&
			parse->measuring == false)) {
		free(p);
		return;
	}
	if (parse->clipping || parse->measuring) {
		stroke = parse->measuring && stroke && fixed == false;
		emit_path(state, p, n, false, false, false);
		if (stroke == false && parse->diagram->shape_count > 0)
			parse->diagram->shape[parse->diagram->shape_count -
					1].stroke_width = 0;
		return;
	}
	if (state->stroke_first && fill && stroke) {
		copy = malloc(n * sizeof(*copy));
		if (copy == NULL) {
			parse->failed = true;
		} else {
			memcpy(copy, p, n * sizeof(*copy));
			emit_path(state, copy, n, false, true, fixed);
			stroke = false;
		}
	}
	emit_path(state, p, n, fill, stroke, fixed && stroke);
}

/**
 * Make the path of an ellipse, or of a rectangle with round corners.
 *
 * \param first  corner to start with: 0 at the top right, 1 at the bottom
 *               right
 */
static float *round_path(float x, float y, float w, float h, float rx,
		float ry, unsigned int first, unsigned int *n)
{
	const float corner[4][6] = {
		{ x + w - rx, y, x + w, y, x + w, y + ry },
		{ x + w, y + h - ry, x + w, y + h, x + w - rx, y + h },
		{ x + rx, y + h, x, y + h, x, y + h - ry },
		{ x, y + ry, x, y, x + rx, y }
	};
	float *p = malloc((4 * 10 + 4) * sizeof(*p));
	bool straight = rx * 2 < w || ry * 2 < h;
	unsigned int i, c = 0;

	if (p == NULL)
		return NULL;
	p[c++] = svgtiny_PATH_MOVE;
	p[c++] = corner[(first + 3) % 4][4];
	p[c++] = corner[(first + 3) % 4][5];
	for (i = 0; i < 4; i++) {
		const float *k = corner[(first + i) % 4];

		if (straight) {
			p[c++] = svgtiny_PATH_LINE;
			p[c++] = k[0];
			p[c++] = k[1];
		}
		p[c++] = svgtiny_PATH_BEZIER;
		p[c++] = k[0] + (k[2] - k[0]) * KAPPA;
		p[c++] = k[1] + (k[3] - k[1]) * KAPPA;
		p[c++] = k[4] + (k[2] - k[4]) * KAPPA;
		p[c++] = k[5] + (k[3] - k[5]) * KAPPA;
		p[c++] = k[4];
		p[c++] = k[5];
	}
	p[c++] = svgtiny_PATH_CLOSE;
	*n = c;
	return p;
}

/** Make the path of a polygon or of lines. */
static float *poly_path(struct svgtiny_text t, bool closed, unsigned int *n)
{
	float *p, *all;

	if (t.s == NULL || t.n > 1 << 24)
		return NULL;
	p = malloc((3 * t.n / 2 + 8) * sizeof(*p));
	if (p == NULL)
		return NULL;
	svgtiny_parse_poly_points(t.s, t.n, p, n);
	if (*n == 0) {
		free(p);
		return NULL;
	}
	p[0] = svgtiny_PATH_MOVE;
	if (closed)
		p[(*n)++] = svgtiny_PATH_CLOSE;
	all = realloc(p, *n * sizeof(*p));
	return all != NULL ? all : p;
}

/** Make the path of an element, NULL if there is nothing to draw. */
static float *make_path(enum svgtiny_element type,
		const struct svgtiny_state *state,
		const struct svgtiny_own *own, unsigned int *n)
{
	const struct svgtiny_text *t = own->value;
	float w = state->viewport_width, h = state->viewport_height;
	float x, y, rx, ry, *p = NULL;

	*n = 0;
	switch (type) {
	case ELEMENT_PATH:
		if (t[VALUE_D].s == NULL || svgtiny_parse_path_data(
				t[VALUE_D].s, t[VALUE_D].n, &p, n) !=
				svgtiny_OK)
			return NULL;
		return p;
	case ELEMENT_POLYGON:
	case ELEMENT_POLYLINE:
		return poly_path(t[VALUE_POINTS], type == ELEMENT_POLYGON, n);
	case ELEMENT_LINE:
		p = malloc(6 * sizeof(*p));
		if (p == NULL)
			return NULL;
		p[0] = svgtiny_PATH_MOVE;
		p[1] = svgtiny_length(t[VALUE_X1], state, w, 0);
		p[2] = svgtiny_length(t[VALUE_Y1], state, h, 0);
		p[3] = svgtiny_PATH_LINE;
		p[4] = svgtiny_length(t[VALUE_X2], state, w, 0);
		p[5] = svgtiny_length(t[VALUE_Y2], state, h, 0);
		*n = 6;
		return p;
	case ELEMENT_CIRCLE:
	case ELEMENT_ELLIPSE:
		x = svgtiny_length(t[VALUE_CX], state, w, 0);
		y = svgtiny_length(t[VALUE_CY], state, h, 0);
		if (type == ELEMENT_CIRCLE) {
			rx = ry = svgtiny_length(t[VALUE_R], state,
					hypotf(w, h) * (float) M_SQRT1_2, 0);
		} else {
			rx = svgtiny_length(t[VALUE_RX], state, w, -1);
			ry = svgtiny_length(t[VALUE_RY], state, h, rx);
			if (rx < 0)
				rx = ry;
		}
		if (!(rx > 0 && ry > 0))
			return NULL;
		return round_path(x - rx, y - ry, 2 * rx, 2 * ry, rx, ry, 1,
				n);
	default:
		break;
	}
	x = svgtiny_length(t[VALUE_X], state, w, 0);
	y = svgtiny_length(t[VALUE_Y], state, h, 0);
	rx = svgtiny_length(t[VALUE_RX], state, w, -1);
	ry = svgtiny_length(t[VALUE_RY], state, h, -1);
	w = svgtiny_length(t[VALUE_WIDTH], state, w, 0);
	h = svgtiny_length(t[VALUE_HEIGHT], state, h, 0);
	if (!(w > 0 && h > 0))
		return NULL;
	if (rx < 0)
		rx = ry;
	if (ry < 0)
		ry = rx;
	rx = fminf(rx, w / 2);
	ry = fminf(ry, h / 2);
	if (rx > 0 && ry > 0)
		return round_path(x, y, w, h, rx, ry, 0, n);
	*n = RECT_LENGTH;
	return rect_path(x, y, w, h);
}

/** Draw the children of an element. */
void svgtiny_draw_children(dom_element *element,
		const struct svgtiny_state *state)
{
	dom_node *child = NULL, *next;
	dom_node_type type;

	dom_node_get_first_child(element, &child);
	while (child != NULL) {
		type = DOM_TEXT_NODE;
		dom_node_get_node_type(child, &type);
		if (type == DOM_ELEMENT_NODE)
			draw_element((dom_element *) child, state, NULL);
		next = NULL;
		if (state->parse->failed == false)
			dom_node_get_next_sibling(child, &next);
		dom_node_unref(child);
		child = next;
	}
}

/** Draw the first child of an element that can be drawn. */
static void draw_switch(dom_element *element,
		const struct svgtiny_state *state)
{
	dom_node *child = NULL, *next;
	enum svgtiny_element type;
	char text[32];
	bool done = false;

	dom_node_get_first_child(element, &child);
	while (child != NULL) {
		type = svgtiny_element_type(child);
		if (done == false && type != ELEMENT_NONE &&
				(svgtiny_get_attribute((dom_element *) child,
				"systemLanguage", text, sizeof(text)) ==
				false || strncmp(text, "en", 2) == 0)) {
			draw_element((dom_element *) child, state, NULL);
			done = true;
		}
		next = NULL;
		if (done == false)
			dom_node_get_next_sibling(child, &next);
		dom_node_unref(child);
		child = next;
	}
}

/**
 * Draw the children of an element in another drawing.
 *
 * \param element    the element
 * \param state      style and place to start with
 * \param clipping   the shapes are for a clip
 * \param measuring  the shapes are only for their places
 * \return the drawing, or NULL without memory
 */
static struct svgtiny_diagram *draw_apart(dom_element *element,
		struct svgtiny_state *state, bool clipping, bool measuring)
{
	struct svgtiny_parse *parse = state->parse;
	struct svgtiny_diagram *outer = parse->diagram, *d = svgtiny_create();
	bool was_clipping = parse->clipping, was_measuring = parse->measuring;

	if (d == NULL) {
		parse->failed = true;
		return NULL;
	}
	parse->diagram = d;
	parse->clipping = clipping;
	parse->measuring = measuring;
	state->clip = svgtiny_NONE;
	parse->servers++;
	svgtiny_draw_children(element, state);
	parse->servers--;
	parse->clipping = was_clipping;
	parse->measuring = was_measuring;
	parse->diagram = outer;
	return d;
}

/** Find the box of all in an element, in the space of its children. */
static void measure(dom_element *element, const struct svgtiny_state *state,
		bool stroke, float box[4])
{
	struct svgtiny_state in = *state;
	struct svgtiny_diagram *d;
	float one[4], w;
	unsigned int i;

	box[0] = box[1] = INFINITY;
	box[2] = box[3] = -INFINITY;
	memcpy(in.ctm, same, sizeof(same));
	if (state->parse->servers >= 8)
		return;
	d = draw_apart(element, &in, false, true);
	if (d == NULL)
		return;
	for (i = 0; i < d->shape_count; i++) {
		svgtiny_path_box(d->shape[i].path, d->shape[i].path_length,
				d->shape[i].matrix, one);
		w = stroke ? d->shape[i].stroke_width / 2 *
				scale_of(d->shape[i].matrix) : 0;
		if (one[0] <= one[2]) {
			add_point(box, one[0] - w, one[1] - w);
			add_point(box, one[2] + w, one[3] + w);
		}
	}
	svgtiny_free(d);
}

/** Get the box of an element as place and size, only zeros if empty. */
static void element_box(dom_element *element,
		const struct svgtiny_state *state, const float *p,
		unsigned int n, bool stroke, float box[4])
{
	float w = 0;

	if (p != NULL) {
		svgtiny_path_box(p, n, same, box);
		if (stroke && is_seen(&state->stroke))
			w = state->stroke_width / 2;
	} else {
		measure(element, state, stroke, box);
	}
	if (!(box[0] <= box[2])) {
		memset(box, 0, 4 * sizeof(*box));
		return;
	}
	box[0] -= w;
	box[1] -= w;
	box[2] += w - box[0];
	box[3] += w - box[1];
}

/** Read the point around which an element is transformed. */
static void read_origin(struct svgtiny_text t,
		const struct svgtiny_state *state, const float box[4],
		float *x, float *y)
{
	struct svgtiny_text word[2] = { { NULL, 0 }, { NULL, 0 } }, swap;
	float v[2];
	size_t i, n = 0;
	int k;

	for (i = 0; i < t.n && n < 2; n++) {
		while (i < t.n && strchr(" \t\r\n,", t.s[i]) != NULL)
			i++;
		word[n].s = t.s + i;
		while (i < t.n && strchr(" \t\r\n,", t.s[i]) == NULL)
			i++;
		word[n].n = t.s + i - word[n].s;
	}
	if ((word[0].n > 0 && (*word[0].s == 't' || *word[0].s == 'b')) ||
			(word[1].n > 0 && (*word[1].s == 'l' ||
			*word[1].s == 'r'))) {
		swap = word[0];
		word[0] = word[1];
		word[1] = swap;
	}
	for (k = 0; k < 2; k++) {
		char first = word[k].n > 0 ? *word[k].s : 'c';

		v[k] = first == 'c' ? box[2 + k] / 2 : first == 'l' ||
				first == 't' ? 0 : first == 'r' ||
				first == 'b' ? box[2 + k] :
				svgtiny_length(word[k], state, box[2 + k], 0);
	}
	*x = v[0];
	*y = v[1];
}

/** Apply the transform of an element to the place in its state. */
static void apply_transform(dom_element *element, struct svgtiny_state *state,
		const struct svgtiny_own *own, const float *p, unsigned int n)
{
	const struct svgtiny_text *t = own->value;
	float box[4] = { 0, 0, state->viewport_width, state->viewport_height };
	float v[10], o[4] = { 0, 0, 0, 0 }, m[6], one[6], x, y;

	if (t[VALUE_TRANSFORM].s == NULL && t[VALUE_CSS_TRANSFORM].s == NULL &&
			t[VALUE_FULL_MATRIX].s == NULL)
		return;
	if (own->box != BOX_VIEW)
		element_box(element, state, p, n, own->box == BOX_STROKE &&
				own->fixed_stroke == false, box);
	if (svgtiny_numbers(t[VALUE_FULL_ORIGIN], o, 4) == 4) {
		x = o[0] + o[1] * box[2];
		y = o[2] + o[3] * box[3];
	} else if (t[VALUE_ORIGIN].s != NULL) {
		read_origin(t[VALUE_ORIGIN], state, box, &x, &y);
	} else {
		x = y = 0;
	}
	x += box[0];
	y += box[1];
	translate(state->ctm, x, y);
	if (svgtiny_numbers(t[VALUE_FULL_MATRIX], v, 10) == 10) {
		v[4] += v[6] * box[2] + v[7] * box[3];
		v[5] += v[8] * box[2] + v[9] * box[3];
		svgtiny_multiply(state->ctm, v, m);
		memcpy(state->ctm, m, sizeof(m));
	}
	if (svgtiny_parse_transform(t[VALUE_CSS_TRANSFORM], true, state,
			box + 2, one) || svgtiny_parse_transform(
			t[VALUE_TRANSFORM], false, state, box + 2, one)) {
		svgtiny_multiply(state->ctm, one, m);
		memcpy(state->ctm, m, sizeof(m));
	}
	translate(state->ctm, -x, -y);
}

/** Take the paths of the shapes in a drawing as parts of a clip. */
static struct svgtiny_clip_path *take_paths(struct svgtiny_diagram *d,
		unsigned int *count)
{
	struct svgtiny_clip_path *part;
	unsigned int i, n = 0;

	part = calloc(d->shape_count + 1, sizeof(*part));
	for (i = 0; i < d->shape_count && part != NULL; i++) {
		struct svgtiny_shape *shape = &d->shape[i];

		if (shape->path == NULL)
			continue;
		transform_path(shape->path, shape->path_length, shape->matrix);
		part[n].path = shape->path;
		part[n].path_length = shape->path_length;
		part[n++].even_odd = shape->even_odd;
		shape->path = NULL;
	}
	*count = n;
	return part;
}

/** Get the place for the content of a clip or a mask. */
static void content_matrix(dom_element *server, const char *units,
		dom_element *element, const float *p, unsigned int n,
		const struct svgtiny_state *state, float m[6])
{
	float box[4], place[6] = { 1, 0, 0, 1, 0, 0 };
	char text[32];

	memcpy(m, state->ctm, sizeof(state->ctm));
	if (svgtiny_get_attribute(server, units, text, sizeof(text)) ==
			false || strcmp(text, "objectBoundingBox") != 0)
		return;
	element_box(element, state, p, n, false, box);
	place[0] = box[2];
	place[3] = box[3];
	place[4] = box[0];
	place[5] = box[1];
	svgtiny_multiply(state->ctm, place, m);
}

/** Add the clip of an element to its state. */
static void apply_clip(dom_element *element, struct svgtiny_state *state,
		const char *id, const float *p, unsigned int n)
{
	struct svgtiny_parse *parse = state->parse;
	struct svgtiny_clip_path *part;
	struct svgtiny_diagram *d;
	struct svgtiny_state in;
	struct svgtiny_own own;
	dom_element *server;
	unsigned int count;

	if (id[0] == '\0' || parse->clipping || parse->measuring ||
			parse->servers >= 4)
		return;
	server = svgtiny_find(parse, id);
	if (server == NULL)
		return;
	if (svgtiny_element_type((dom_node *) server) == ELEMENT_CLIP_PATH) {
		svgtiny_inherit_state(&in, server, parse);
		in.depth = state->depth + 1;
		in.viewport_width = state->viewport_width;
		in.viewport_height = state->viewport_height;
		content_matrix(server, "clipPathUnits", element, p, n, state,
				in.ctm);
		svgtiny_read_style(server, &in, &own);
		if (strcmp(own.clip, id) != 0) {
			parse->servers++;
			apply_clip(element, state, own.clip, p, n);
			parse->servers--;
		}
		apply_transform(server, &in, &own, NULL, 0);
		svgtiny_end_style(&own);
		d = draw_apart(server, &in, true, false);
		part = d != NULL ? take_paths(d, &count) : NULL;
		if (part != NULL)
			state->clip = add_clip(parse, state->clip, part,
					count);
		else
			parse->failed = true;
		if (d != NULL)
			svgtiny_free(d);
	}
	dom_node_unref(server);
}

/** Tell if a text has a word. */
static bool has_word(struct svgtiny_text t, const char *word)
{
	return memmem(t.s, t.n, word, strlen(word)) != NULL;
}

/** Add a clip that is a basic shape of CSS to the state of an element. */
static void apply_shape(dom_element *element, struct svgtiny_state *state,
		const struct svgtiny_own *own, const float *p, unsigned int n)
{
	struct svgtiny_parse *parse = state->parse;
	struct svgtiny_text t = own->shape;
	float box[4] = { 0, 0, state->viewport_width, state->viewport_height };
	struct svgtiny_clip_path *part;
	unsigned int count = 0;
	char *text;

	if (t.s == NULL || t.n == 0 || parse->clipping || parse->measuring ||
			parse->servers >= 4)
		return;
	if (has_word(t, "view-box") == false)
		element_box(element, state, p, n, has_word(t, "fill-box") ==
				false && has_word(t, "content-box") == false &&
				has_word(t, "padding-box") == false, box);
	text = strndup(t.s, t.n);
	part = calloc(1, sizeof(*part));
	if (text != NULL && part != NULL) {
		part->path = svgtiny_shape_path(text, box, &part->path_length,
				&part->even_odd);
		if (part->path != NULL && part->path_length > 0) {
			transform_path(part->path, part->path_length,
					state->ctm);
			count = 1;
		}
		state->clip = add_clip(parse, state->clip, part, count);
	} else {
		free(part);
		parse->failed = true;
	}
	free(text);
}

/** Tell if a mask only hides what is outside of its paths. */
static bool is_plain_mask(const struct svgtiny_diagram *d, bool alpha)
{
	unsigned int i;

	for (i = 0; i < d->shape_count; i++) {
		const struct svgtiny_shape *shape = &d->shape[i];

		if (shape->path == NULL || shape->clip != svgtiny_NONE ||
				shape->fill_paint != svgtiny_NONE ||
				shape->stroke_paint != svgtiny_NONE ||
				shape->stroke != svgtiny_TRANSPARENT ||
				shape->fill_opacity < 0.999f ||
				(alpha == false && shape->fill != 0xffffff))
			return false;
	}
	return true;
}

/**
 * Find the mask of an element. A simple one is added to the clip.
 *
 * \param alpha  updated with whether the opacity of the mask counts
 * \return a drawing for the mask, or NULL
 */
static struct svgtiny_diagram *make_mask(dom_element *element,
		struct svgtiny_state *state, const struct svgtiny_own *own,
		const float *p, unsigned int n, int *alpha)
{
	struct svgtiny_parse *parse = state->parse;
	struct svgtiny_diagram *d = NULL;
	struct svgtiny_clip_path *part;
	struct svgtiny_state in;
	struct svgtiny_own mask;
	dom_element *server;
	unsigned int count;

	if (own->mask[0] == '\0' || parse->clipping || parse->measuring ||
			parse->servers >= 4)
		return NULL;
	server = svgtiny_find(parse, own->mask);
	if (server == NULL)
		return NULL;
	if (svgtiny_element_type((dom_node *) server) == ELEMENT_MASK) {
		svgtiny_inherit_state(&in, server, parse);
		in.depth = state->depth + 1;
		in.viewport_width = state->viewport_width;
		in.viewport_height = state->viewport_height;
		content_matrix(server, "maskContentUnits", element, p, n,
				state, in.ctm);
		svgtiny_read_style(server, &in, &mask);
		*alpha = own->mask_mode == 0 ? mask.mask_alpha :
				own->mask_mode == 'a';
		svgtiny_end_style(&mask);
		d = draw_apart(server, &in, false, false);
		if (d != NULL && is_plain_mask(d, *alpha)) {
			part = take_paths(d, &count);
			if (part != NULL)
				state->clip = add_clip(parse, state->clip,
						part, count);
			else
				parse->failed = true;
			svgtiny_free(d);
			d = NULL;
		}
	}
	dom_node_unref(server);
	return d;
}

/** Read the filters of an element, NULL if it has none. */
static struct svgtiny_filtering *make_filtering(dom_element *element,
		const struct svgtiny_state *state,
		const struct svgtiny_own *own, const float *p, unsigned int n)
{
	struct svgtiny_text t = own->value[VALUE_FILTER];
	float box[4];

	if (t.s == NULL || t.n == 0 || (t.n == 4 && memcmp(t.s, "none", 4) ==
			0) || state->parse->clipping ||
			state->parse->measuring || state->parse->servers >= 4)
		return NULL;
	element_box(element, state, p, n, false, box);
	return svgtiny_make_filtering(t, state, box);
}

/* library internal interface */
struct svgtiny_diagram *svgtiny_draw_target(dom_element *element,
		const struct svgtiny_state *state)
{
	struct svgtiny_parse *parse = state->parse;
	struct svgtiny_diagram *outer = parse->diagram, *d = svgtiny_create();

	if (d == NULL)
		return NULL;
	parse->diagram = d;
	parse->servers++;
	draw_element(element, state, NULL);
	parse->servers--;
	parse->diagram = outer;
	return d;
}

/**
 * Start shapes that are drawn as one picture.
 *
 * \return place of the group in the list, or svgtiny_NONE
 */
static int start_group(struct svgtiny_parse *parse, float opacity,
		struct svgtiny_diagram *mask, int alpha,
		struct svgtiny_filtering *filtering,
		const struct svgtiny_own *own)
{
	struct svgtiny_shape *shape;

	if ((mask == NULL && opacity >= 1 && filtering == NULL &&
			own->blend[0] == '\0' && own->isolated == false) ||
			parse->clipping ||
			parse->measuring)
		return svgtiny_NONE;
	shape = add_shape(parse);
	if (shape == NULL) {
		if (mask != NULL)
			svgtiny_free(mask);
		svgtiny_free_filtering(filtering);
		return svgtiny_NONE;
	}
	shape->group_opacity = opacity;
	shape->mask = mask;
	shape->mask_alpha = alpha;
	shape->filtering = filtering;
	strcpy(shape->blend, own->blend);
	return parse->diagram->shape_count - 1;
}

/** End shapes that are drawn as one picture. */
static void end_group(struct svgtiny_parse *parse, int group)
{
	struct svgtiny_diagram *d = parse->diagram;
	struct svgtiny_shape *shape, *first;
	unsigned int count;
	bool fill, stroke;

	if (group == svgtiny_NONE)
		return;
	shape = &d->shape[group];
	count = d->shape_count - group - 1;
	if (shape->filtering != NULL) {
		shape->group = count;
		return;
	}
	if (count == 0) {
		if (shape->mask != NULL)
			svgtiny_free(shape->mask);
		d->shape_count--;
		return;
	}
	first = shape + 1;
	fill = first->fill != svgtiny_TRANSPARENT ||
			first->fill_paint != svgtiny_NONE;
	stroke = first->stroke != svgtiny_TRANSPARENT ||
			first->stroke_paint != svgtiny_NONE;
	if (count == 1 && shape->mask == NULL && shape->blend[0] == '\0' &&
			first->path != NULL &&
			(fill && stroke) == false) {
		first->fill_opacity *= shape->group_opacity;
		first->stroke_opacity *= shape->group_opacity;
		*shape = *first;
		d->shape_count--;
		return;
	}
	shape->group = count;
}

/** Add one piece of text to the drawing. */
static void add_text(const struct svgtiny_state *state, struct run *run,
		char *text, float x, float y, bool placed)
{
	struct svgtiny_shape *shape;

	if (state->invisible || state->parse->clipping ||
			state->parse->measuring) {
		free(text);
		return;
	}
	shape = add_shape(state->parse);
	if (shape == NULL) {
		free(text);
		return;
	}
	shape->text = text;
	shape->text_follows = placed == false && run->started;
	if (shape->text_follows) {
		x *= scale_of(state->ctm);
		y *= scale_of(state->ctm);
	} else {
		svgtiny_apply(state->ctm, &x, &y);
	}
	shape->text_x = x;
	shape->text_y = y;
	shape->text_size = state->font_size * scale_of(state->ctm);
	shape->text_anchor = state->anchor == 'm' ? 1 :
			state->anchor == 'e' ? 2 : 0;
	shape->text_bold = state->bold;
	shape->text_italic = state->italic;
	shape->text_family = state->family;
	shape->fill = state->fill.kind == PAINT_COLOUR ? state->fill.colour :
			state->fill.kind == PAINT_CURRENT ? state->colour :
			svgtiny_TRANSPARENT;
	shape->fill_opacity = state->fill_opacity * state->fill.opacity;
	shape->clip = state->clip;
	run->started = true;
}

/** Copy a text with only single spaces, NULL if it is empty. */
static char *clean_text(dom_string *data, struct run *run)
{
	const char *s = dom_string_data(data);
	size_t n = dom_string_byte_length(data), i, k = 0;
	char *text;

	if (n > TEXT_MAX)
		n = TEXT_MAX;
	text = malloc(n + 2);
	if (text == NULL)
		return NULL;
	for (i = 0; i < n; i++) {
		if (s[i] == ' ' || (s[i] >= '\t' && s[i] <= '\r')) {
			run->space = run->started || k > 0;
			continue;
		}
		if (run->space)
			text[k++] = ' ';
		run->space = false;
		text[k++] = s[i];
	}
	text[k] = '\0';
	if (k == 0) {
		free(text);
		return NULL;
	}
	return text;
}

/** Draw the text in an element and in the parts of it. */
static void draw_text(dom_element *element, const struct svgtiny_state *state,
		const struct svgtiny_own *own, struct run *run)
{
	float w = state->viewport_width, h = state->viewport_height;
	bool placed = own->value[VALUE_X].s != NULL ||
			own->value[VALUE_Y].s != NULL;
	float x = svgtiny_length(own->value[VALUE_X], state, w, 0) +
			svgtiny_length(own->value[VALUE_DX], state, w, 0);
	float y = svgtiny_length(own->value[VALUE_Y], state, h, 0) +
			svgtiny_length(own->value[VALUE_DY], state, h, 0);
	dom_node *child = NULL, *next;
	struct svgtiny_state in;
	struct svgtiny_own part;
	enum svgtiny_element kind;
	dom_node_type type;
	dom_string *data;
	char *text;

	if (state->depth >= DEPTH_MAX)
		return;
	dom_node_get_first_child(element, &child);
	while (child != NULL) {
		type = DOM_COMMENT_NODE;
		dom_node_get_node_type(child, &type);
		if (type == DOM_TEXT_NODE || type == DOM_CDATA_SECTION_NODE) {
			data = NULL;
			dom_node_get_node_value(child, &data);
			if (placed)
				run->space = false;
			text = data != NULL ? clean_text(data, run) : NULL;
			if (text != NULL) {
				add_text(state, run, text, x, y, placed);
				placed = false;
				x = y = 0;
			}
			if (data != NULL)
				dom_string_unref(data);
		} else if (type == DOM_ELEMENT_NODE) {
			kind = svgtiny_element_type(child);
			in = *state;
			in.depth++;
			if (kind == ELEMENT_TSPAN || kind == ELEMENT_A) {
				svgtiny_read_style((dom_element *) child, &in,
						&part);
				if (part.hidden == false) {
					bool own_place = part.value[VALUE_X].s
						!= NULL || part.value[VALUE_Y].
						s != NULL;

					if (placed && own_place == false) {
						part.value[VALUE_X] =
							own->value[VALUE_X];
						part.value[VALUE_Y] =
							own->value[VALUE_Y];
						placed = false;
					}
					draw_text((dom_element *) child, &in,
							&part, run);
				}
				svgtiny_end_style(&part);
			}
		}
		next = NULL;
		dom_node_get_next_sibling(child, &next);
		dom_node_unref(child);
		child = next;
	}
}

/** Set up the space inside of an svg or symbol element. */
static bool enter_viewport(struct svgtiny_state *state,
		const struct svgtiny_own *own, float w, float h)
{
	float fit[6], m[6];

	if (!(w > 0 && h > 0))
		return false;
	if (own->overflows == false)
		clip_rect(state, w, h);
	svgtiny_fit_box(own, w, h, fit, &state->viewport_width,
			&state->viewport_height);
	svgtiny_multiply(state->ctm, fit, m);
	memcpy(state->ctm, m, sizeof(m));
	return is_usable(m);
}

/** Draw what a use element refers to. */
static void draw_use(dom_element *element, struct svgtiny_state *state,
		const struct svgtiny_own *own)
{
	struct svgtiny_parse *parse = state->parse;
	const struct svgtiny_active *a;
	struct svgtiny_active now;
	char id[ID_SIZE];
	dom_element *used;

	if (own->value[VALUE_HREF].s == NULL ||
			svgtiny_get_id(own->value[VALUE_HREF], id) == false)
		return;
	used = svgtiny_find(parse, id);
	if (used == NULL)
		return;
	for (a = parse->active; a != NULL && a->element != used; a = a->outer)
		;
	if (a == NULL) {
		now.element = used;
		now.outer = parse->active;
		parse->active = &now;
		translate(state->ctm, svgtiny_length(own->value[VALUE_X],
				state, state->viewport_width, 0),
				svgtiny_length(own->value[VALUE_Y], state,
				state->viewport_height, 0));
		draw_element(used, state, element);
		parse->active = now.outer;
	}
	dom_node_unref(used);
}

/** Get the size of an svg or symbol element, from a use element first. */
static float viewport_size(const struct svgtiny_state *state,
		const struct svgtiny_own *own, dom_element *user, bool width)
{
	enum svgtiny_value value = width ? VALUE_WIDTH : VALUE_HEIGHT;
	float whole = width ? state->viewport_width : state->viewport_height;
	float size = svgtiny_length(own->value[value], state, whole, whole);
	char text[32];
	struct svgtiny_text t = { text, 0 };

	if (user != NULL && svgtiny_get_attribute(user, width ? "width" :
			"height", text, sizeof(text))) {
		t.n = strlen(text);
		size = svgtiny_length(t, state, whole, size);
	}
	return size;
}

/** Draw the inside of an element that holds others. */
static void draw_container(dom_element *element, enum svgtiny_element type,
		struct svgtiny_state *state, const struct svgtiny_own *own,
		dom_element *user)
{
	struct run run = { false, false };

	if (type == ELEMENT_SVG || type == ELEMENT_SYMBOL) {
		float w = viewport_size(state, own, user, true);
		float h = viewport_size(state, own, user, false);

		if (type == ELEMENT_SVG)
			translate(state->ctm, svgtiny_length(
					own->value[VALUE_X], state,
					state->viewport_width, 0),
					svgtiny_length(own->value[VALUE_Y],
					state, state->viewport_height, 0));
		if (enter_viewport(state, own, w, h))
			svgtiny_draw_children(element, state);
	} else if (type == ELEMENT_USE) {
		draw_use(element, state, own);
	} else if (type == ELEMENT_SWITCH) {
		draw_switch(element, state);
	} else if (type == ELEMENT_TEXT) {
		draw_text(element, state, own, &run);
	} else {
		svgtiny_draw_children(element, state);
	}
}

/**
 * Draw an element.
 *
 * \param element  the element
 * \param outer    style and place of what it is in
 * \param user     use element that refers to it, or NULL
 */
static void draw_element(dom_element *element,
		const struct svgtiny_state *outer, dom_element *user)
{
	struct svgtiny_parse *parse = outer->parse;
	enum svgtiny_element type;
	struct svgtiny_diagram *mask;
	struct svgtiny_state state;
	struct svgtiny_own own;
	bool leaf = false;
	unsigned int n = 0;
	float *p = NULL;
	int group, alpha = 0;

	if (outer->depth >= DEPTH_MAX || parse->failed ||
			parse->elements >= ELEMENTS_MAX)
		return;
	parse->elements++;
	type = svgtiny_element_type((dom_node *) element);
	switch (type) {
	case ELEMENT_CIRCLE:
	case ELEMENT_ELLIPSE:
	case ELEMENT_LINE:
	case ELEMENT_PATH:
	case ELEMENT_POLYGON:
	case ELEMENT_POLYLINE:
	case ELEMENT_RECT:
		leaf = true;
		break;
	case ELEMENT_A:
	case ELEMENT_G:
	case ELEMENT_SVG:
	case ELEMENT_SWITCH:
	case ELEMENT_TEXT:
	case ELEMENT_USE:
		break;
	case ELEMENT_SYMBOL:
		if (user != NULL)
			break;
		return;
	default:
		return;
	}
	state = *outer;
	state.depth++;
	svgtiny_read_style(element, &state, &own);
	if (leaf && own.hidden == false)
		p = make_path(type, &state, &own, &n);
	if (own.hidden || (leaf && (p == NULL || n == 0)) ||
			(own.opacity <= 0 && parse->measuring == false &&
			parse->clipping == false)) {
		free(p);
		svgtiny_end_style(&own);
		return;
	}
	apply_transform(element, &state, &own, p, n);
	apply_clip(element, &state, own.clip, p, n);
	apply_shape(element, &state, &own, p, n);
	mask = make_mask(element, &state, &own, p, n, &alpha);
	group = start_group(parse, own.opacity, mask, alpha,
			make_filtering(element, &state, &own, p, n), &own);
	if (leaf)
		draw_path(&state, p, n, own.fixed_stroke);
	else if (is_usable(state.ctm))
		draw_container(element, type, &state, &own, user);
	end_group(parse, group);
	svgtiny_end_style(&own);
}

/**
 * Find the size of the root element and place the drawing in the viewport.
 *
 * \param part  the root is a part of a page: without a view box its content
 *              keeps its size
 * \return whether anything can be seen
 */
static bool fit_root(struct svgtiny_state *state, const struct svgtiny_own *own,
		int viewport_width, int viewport_height, bool part)
{
	const struct svgtiny_text *t = own->value;
	struct svgtiny_diagram *d = state->parse->diagram;
	float box[4], width = -1, height = -1, w, h, m[6];
	bool boxed = svgtiny_numbers(t[VALUE_VIEW_BOX], box, 4) == 4;

	if (t[VALUE_WIDTH].s != NULL && memchr(t[VALUE_WIDTH].s, '%',
			t[VALUE_WIDTH].n) == NULL)
		width = svgtiny_length(t[VALUE_WIDTH], state, 0, -1);
	if (t[VALUE_HEIGHT].s != NULL && memchr(t[VALUE_HEIGHT].s, '%',
			t[VALUE_HEIGHT].n) == NULL)
		height = svgtiny_length(t[VALUE_HEIGHT], state, 0, -1);
	d->own_width = fminf(width, 1e6f);
	d->own_height = fminf(height, 1e6f);
	w = width >= 0 ? d->own_width : svgtiny_length(t[VALUE_WIDTH], state,
			viewport_width, viewport_width);
	h = height >= 0 ? d->own_height : svgtiny_length(t[VALUE_HEIGHT],
			state, viewport_height, viewport_height);
	d->width = fmaxf(0, fminf(w, 1e6f));
	d->height = fmaxf(0, fminf(h, 1e6f));
	if (boxed && !(box[2] > 0 && box[3] > 0)) {
		d->ratio = -1;
		return false;
	}
	if (d->own_width > 0 && d->own_height > 0)
		d->ratio = d->own_width / d->own_height;
	else if (boxed)
		d->ratio = box[2] / box[3];
	w = d->width;
	h = d->height;
	if (d->fit != 0 && viewport_width > 0 && viewport_height > 0) {
		d->width = w = viewport_width;
		d->height = h = viewport_height;
		if (part == false && boxed == false && d->own_width > 0 &&
				d->own_height > 0) {
			state->ctm[0] = w / d->own_width;
			state->ctm[3] = h / d->own_height;
			w = d->own_width;
			h = d->own_height;
		}
	}
	svgtiny_fit_box(own, w, h, m, &state->viewport_width,
			&state->viewport_height);
	if (boxed)
		memcpy(state->ctm, m, sizeof(m));
	return is_usable(state->ctm);
}

/** Ignore a message of the parser. */
static void ignore_msg(uint32_t severity, void *ctx, const char *msg, ...)
{
	UNUSED(severity);
	UNUSED(ctx);
	UNUSED(msg);
}

/* library internal interface */
svgtiny_code svgtiny_read_document(const char *buffer, size_t size,
		dom_document **document)
{
	dom_xml_parser *parser;
	bool ok;

	parser = dom_xml_parser_create(NULL, NULL, ignore_msg, NULL, document);
	if (parser == NULL)
		return svgtiny_LIBDOM_ERROR;
	ok = dom_xml_parser_parse_chunk(parser, (uint8_t *) buffer, size) ==
			DOM_XML_OK && dom_xml_parser_completed(parser) ==
			DOM_XML_OK;
	if (ok == false)
		dom_node_unref(*document);
	dom_xml_parser_destroy(parser);
	return ok ? svgtiny_OK : svgtiny_LIBDOM_ERROR;
}

/** Fill the whole drawing with the background colour of the root element. */
static void draw_background(const struct svgtiny_state *state,
		const struct svgtiny_own *own)
{
	const struct svgtiny_diagram *d = state->parse->diagram;
	struct svgtiny_state plain;
	float *p;

	svgtiny_start_state(&plain, state->parse);
	plain.colour = state->colour;
	plain.fill = own->background;
	p = rect_path(0, 0, d->width, d->height);
	if (p == NULL)
		state->parse->failed = true;
	else
		draw_path(&plain, p, RECT_LENGTH, false);
}

/** Draw the root element. */
static void draw_root(dom_element *svg, struct svgtiny_parse *parse, int width,
		int height)
{
	struct svgtiny_state state;
	struct svgtiny_own own;
	char text[4];
	bool part, seen;
	int group;

	part = svgtiny_get_attribute(svg, "ns-inline", text, sizeof(text));
	svgtiny_start_state(&state, parse);
	state.viewport_width = width;
	state.viewport_height = height;
	svgtiny_read_style(svg, &state, &own);
	seen = fit_root(&state, &own, width, height, part);
	if (part == false && own.background.kind != PAINT_NONE)
		draw_background(&state, &own);
	if (seen) {
		apply_transform(svg, &state, &own, NULL, 0);
		group = start_group(parse, own.opacity, NULL, 0,
				part ? NULL : make_filtering(svg, &state, &own,
				NULL, 0), &own);
		svgtiny_draw_children(svg, &state);
		end_group(parse, group);
	}
	svgtiny_end_style(&own);
}

/**
 * Create a new svgtiny_diagram structure.
 */
struct svgtiny_diagram *svgtiny_create(void)
{
	return calloc(1, sizeof(struct svgtiny_diagram));
}

/**
 * Parse a block of memory into a svgtiny_diagram.
 */
svgtiny_code svgtiny_parse(struct svgtiny_diagram *diagram,
		const char *buffer, size_t size, const char *url,
		int viewport_width, int viewport_height)
{
	struct svgtiny_parse parse;
	dom_element *svg = NULL;
	svgtiny_code code;

	assert(diagram);
	assert(buffer);
	UNUSED(url);

	memset(&parse, 0, sizeof(parse));
	parse.diagram = diagram;
	code = svgtiny_read_document(buffer, size, &parse.document);
	if (code != svgtiny_OK)
		return code;
	if (dom_document_get_document_element(parse.document, &svg) !=
			DOM_NO_ERR || svg == NULL) {
		code = svgtiny_SVG_ERROR;
	} else if (svgtiny_element_type((dom_node *) svg) != ELEMENT_SVG) {
		code = svgtiny_NOT_SVG;
	} else {
		svgtiny_read_sheets(&parse, (dom_node *) svg);
		draw_root(svg, &parse, viewport_width, viewport_height);
		svgtiny_free_sheets(&parse);
		if (parse.failed)
			code = svgtiny_OUT_OF_MEMORY;
	}
	if (svg != NULL)
		dom_node_unref(svg);
	dom_node_unref(parse.document);
	return code;
}

/**
 * Free all memory used by a diagram.
 */
void svgtiny_free(struct svgtiny_diagram *svg)
{
	unsigned int i, k;

	assert(svg);
	for (i = 0; i < svg->shape_count; i++) {
		free(svg->shape[i].path);
		free(svg->shape[i].text);
		free(svg->shape[i].dash);
		if (svg->shape[i].mask != NULL)
			svgtiny_free(svg->shape[i].mask);
		svgtiny_free_filtering(svg->shape[i].filtering);
	}
	for (i = 0; i < svg->paint_count; i++) {
		free(svg->paint[i].stop);
		free(svg->paint[i].pixels);
		if (svg->paint[i].tile != NULL)
			svgtiny_free(svg->paint[i].tile);
	}
	for (i = 0; i < svg->clip_count; i++) {
		for (k = 0; k < svg->clip[i].part_count; k++)
			free(svg->clip[i].part[k].path);
		free(svg->clip[i].part);
	}
	free(svg->shape);
	free(svg->paint);
	free(svg->clip);
	free(svg);
}

/*
 * This file is part of Libsvgtiny
 * Licensed under the MIT License,
 *                http://opensource.org/licenses/mit-license.php
 */

/**
 * \file
 * Filter elements of an SVG drawing.
 */

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include <dom/dom.h>

#include "svgtiny.h"
#include "svgtiny_internal.h"

/** Most primitives in a filter */
#define PRIMITIVES_MAX 200
/** Most numbers in a list */
#define NUMBERS_MAX 1024
/** Most characters in a list of numbers */
#define TEXT_MAX 16384

/** Name of the result of a primitive */
struct result {
	char name[ID_SIZE];
};

/** Names of primitives in the order of their types */
static const char *const primitive_names[] = { "feBlend", "feColorMatrix",
		"feComponentTransfer", "feComposite", "feConvolveMatrix",
		"feDiffuseLighting", "feDisplacementMap", "feDropShadow",
		"feFlood", "feGaussianBlur", "feImage", "feMerge",
		"feMorphology", "feOffset", "feSpecularLighting", "feTile",
		"feTurbulence" };

/** Get the place of the name of an element in a list, -1 if it is not in it. */
static int find_element(dom_node *node, const char *const *names, int count)
{
	dom_node_type type = DOM_DOCUMENT_NODE;
	dom_string *name = NULL;
	const char *s;
	int i, found = -1;

	dom_node_get_node_type(node, &type);
	if (type != DOM_ELEMENT_NODE || dom_node_get_node_name(node, &name) !=
			DOM_NO_ERR || name == NULL)
		return -1;
	s = strrchr(dom_string_data(name), ':');
	s = s == NULL ? dom_string_data(name) : s + 1;
	for (i = 0; i < count && found < 0; i++)
		if (strcmp(s, names[i]) == 0)
			found = i;
	dom_string_unref(name);
	return found;
}

/** Read numbers from an attribute. */
static unsigned int read_numbers(dom_element *e, const char *name, float *out,
		unsigned int count)
{
	char text[256];
	struct svgtiny_text t = { text, 0 };

	if (svgtiny_get_attribute(e, name, text, sizeof(text)) == false)
		return 0;
	t.n = strlen(text);
	return svgtiny_numbers(t, out, count);
}

/** Read one number from an attribute. */
static float read_one(dom_element *e, const char *name, float usual)
{
	float v;

	return read_numbers(e, name, &v, 1) == 1 && isfinite(v) ? v : usual;
}

/** Read a list of numbers of any length from an attribute. */
static float *read_list(dom_element *e, const char *name, unsigned int *count)
{
	char *text = malloc(TEXT_MAX);
	float *v = malloc(NUMBERS_MAX * sizeof(*v));
	struct svgtiny_text t = { text, 0 };

	*count = 0;
	if (text != NULL && v != NULL && svgtiny_get_attribute(e, name, text,
			TEXT_MAX)) {
		t.n = strlen(text);
		*count = svgtiny_numbers(t, v, NUMBERS_MAX);
	}
	free(text);
	if (*count == 0) {
		free(v);
		v = NULL;
	}
	return v;
}

/** Read the place and size of a filter or a primitive. */
static void read_region(dom_element *e, const struct svgtiny_state *state,
		bool in_box, struct svgtiny_filter_length out[4])
{
	static const char *const names[] = { "x", "y", "width", "height" };
	char text[64];
	int i;

	for (i = 0; i < 4; i++) {
		struct svgtiny_text t = { text, 0 };

		out[i].kind = svgtiny_LENGTH_UNSET;
		if (svgtiny_get_attribute(e, names[i], text, sizeof(text)) ==
				false)
			continue;
		t.n = strlen(text);
		out[i].v = svgtiny_length(t, state, 1, NAN);
		if (isfinite(out[i].v) == false || (i > 1 && out[i].v < 0))
			continue;
		out[i].kind = in_box || strchr(text, '%') != NULL ?
				svgtiny_LENGTH_PART : svgtiny_LENGTH_USER;
	}
}

/** Read which picture a primitive works on. */
static int read_input(dom_element *e, const char *name,
		const struct result *results, int count)
{
	char text[ID_SIZE];
	int i;

	if (svgtiny_get_attribute(e, name, text, sizeof(text))) {
		if (strcmp(text, "SourceGraphic") == 0)
			return svgtiny_IN_GRAPHIC;
		if (strcmp(text, "SourceAlpha") == 0)
			return svgtiny_IN_ALPHA;
		if (strcmp(text, "BackgroundImage") == 0 ||
				strcmp(text, "BackgroundAlpha") == 0 ||
				strcmp(text, "FillPaint") == 0 ||
				strcmp(text, "StrokePaint") == 0)
			return svgtiny_IN_NOTHING;
		for (i = count - 1; i >= 0; i--)
			if (results[i].name[0] != '\0' && strcmp(text,
					results[i].name) == 0)
				return i;
	}
	return count > 0 ? count - 1 : svgtiny_IN_GRAPHIC;
}

/** Read the functions for the parts of the colours. */
static void read_transfer(dom_element *e, struct svgtiny_primitive *p)
{
	static const char *const names[] = { "feFuncR", "feFuncG", "feFuncB",
			"feFuncA" };
	dom_node *child = NULL, *next;
	struct svgtiny_transfer *t;
	char type[16];
	int which;

	for (which = 0; which < 4; which++)
		p->transfer[which].type = 'i';
	dom_node_get_first_child(e, &child);
	while (child != NULL) {
		which = find_element(child, names, 4);
		if (which >= 0) {
			dom_element *f = (dom_element *) child;

			t = &p->transfer[which];
			free(t->table);
			t->table = read_list(f, "tableValues", &t->count);
			t->slope = read_one(f, "slope", 1);
			t->intercept = read_one(f, "intercept", 0);
			t->amplitude = read_one(f, "amplitude", 1);
			t->exponent = read_one(f, "exponent", 1);
			t->offset = read_one(f, "offset", 0);
			if (svgtiny_get_attribute(f, "type", type,
					sizeof(type)) == false)
				type[0] = 'i';
			t->type = strcmp(type, "table") == 0 ||
					strcmp(type, "discrete") == 0 ||
					strcmp(type, "linear") == 0 ||
					strcmp(type, "gamma") == 0 ?
					type[0] : 'i';
		}
		next = NULL;
		dom_node_get_next_sibling(child, &next);
		dom_node_unref(child);
		child = next;
	}
}

/** Read the pictures that are put over each other. */
static void read_merge(dom_element *e, struct svgtiny_primitive *p,
		const struct result *results, int count)
{
	static const char *const names[] = { "feMergeNode" };
	dom_node *child = NULL, *next;
	int *merge;

	dom_node_get_first_child(e, &child);
	while (child != NULL) {
		if (find_element(child, names, 1) == 0) {
			merge = svgtiny_grow(p->merge, p->merge_count,
					sizeof(*merge));
			if (merge != NULL) {
				p->merge = merge;
				merge[p->merge_count++] = read_input(
						(dom_element *) child, "in",
						results, count);
			}
		}
		next = NULL;
		dom_node_get_next_sibling(child, &next);
		dom_node_unref(child);
		child = next;
	}
}

/** Read the light of a primitive, only the first one counts. */
static void read_light(dom_element *e, struct svgtiny_primitive *p)
{
	static const char *const names[] = { "feDistantLight", "fePointLight",
			"feSpotLight" };
	static const char *const parts[3][8] = {
			{ "azimuth", "elevation" }, { "x", "y", "z" },
			{ "x", "y", "z", "pointsAtX", "pointsAtY", "pointsAtZ",
			"specularExponent", "limitingConeAngle" } };
	dom_node *child = NULL, *next;
	int which, i;

	dom_node_get_first_child(e, &child);
	while (child != NULL) {
		which = p->v[3] == 0 ? find_element(child, names, 3) : -1;
		if (which >= 0) {
			p->v[3] = "dps"[which];
			for (i = 0; i < 8 && parts[which][i] != NULL; i++)
				p->v[4 + i] = read_one((dom_element *) child,
						parts[which][i], i == 6 ? 1 :
						i == 7 ? NAN : 0);
		}
		next = NULL;
		dom_node_get_next_sibling(child, &next);
		dom_node_unref(child);
		child = next;
	}
}

/** Read the letter of a part of a colour. */
static int read_channel(dom_element *e, const char *name)
{
	char text[4];

	if (svgtiny_get_attribute(e, name, text, sizeof(text)) == false ||
			text[1] != '\0')
		return 3;
	return text[0] == 'R' ? 0 : text[0] == 'G' ? 1 : text[0] == 'B' ? 2 : 3;
}

/** Read the numbers of a convolution. */
static void read_kernel(dom_element *e, struct svgtiny_primitive *p)
{
	float order[2] = { 3, 3 }, sum = 0;
	unsigned int i, n = read_numbers(e, "order", order, 2);

	if (n == 1)
		order[1] = order[0];
	for (i = 0; i < 2; i++)
		p->n[i] = order[i] >= 1 && order[i] <= 32 && order[i] ==
				floorf(order[i]) ? order[i] : 0;
	p->values = read_list(e, "kernelMatrix", &p->value_count);
	if (p->value_count != (unsigned int) (p->n[0] * p->n[1]))
		p->n[0] = 0;
	for (i = 0; i < p->value_count; i++)
		sum += p->values[i];
	p->v[0] = read_one(e, "divisor", 0);
	if (p->v[0] == 0)
		p->v[0] = sum == 0 ? 1 : sum;
	p->v[1] = read_one(e, "bias", 0);
	p->n[2] = read_one(e, "targetX", p->n[0] / 2);
	p->n[3] = read_one(e, "targetY", p->n[1] / 2);
	if (p->n[2] < 0 || p->n[2] >= p->n[0] || p->n[3] < 0 || p->n[3] >=
			p->n[1])
		p->n[0] = 0;
}

/** Read what an image shows. */
static void read_image(dom_element *e, const struct svgtiny_state *state,
		struct svgtiny_primitive *p)
{
	struct svgtiny_state in;
	dom_element *target;
	char *href = malloc(TEXT_MAX * 8);

	if (href != NULL && svgtiny_get_attribute(e, "href", href, TEXT_MAX *
			8)) {
		p->href = strdup(href);
		target = href[0] == '#' && state->parse->servers < 4 ?
				svgtiny_find(state->parse, href + 1) : NULL;
		if (target != NULL) {
			svgtiny_inherit_state(&in, target, state->parse);
			in.depth = state->depth + 1;
			in.viewport_width = state->viewport_width;
			in.viewport_height = state->viewport_height;
			p->drawing = svgtiny_draw_target(target, &in);
			dom_node_unref(target);
		}
	}
	free(href);
	svgtiny_get_attribute(e, "preserveAspectRatio", p->ratio,
			sizeof(p->ratio));
}

/** Read what is special for a type of primitive. */
static void read_special(dom_element *e, const struct svgtiny_state *state,
		struct svgtiny_primitive *p, const struct result *results,
		int count)
{
	unsigned int n;
	char text[8];

	switch (p->type) {
	case svgtiny_FE_BLEND:
		svgtiny_get_attribute(e, "mode", p->mode, sizeof(p->mode));
		p->in2 = read_input(e, "in2", results, count);
		break;
	case svgtiny_FE_COLOR_MATRIX:
		svgtiny_get_attribute(e, "type", p->mode, sizeof(p->mode));
		p->values = read_list(e, "values", &p->value_count);
		break;
	case svgtiny_FE_COMPONENT_TRANSFER:
		read_transfer(e, p);
		break;
	case svgtiny_FE_COMPOSITE:
		svgtiny_get_attribute(e, "operator", p->mode, sizeof(p->mode));
		p->in2 = read_input(e, "in2", results, count);
		p->v[0] = read_one(e, "k1", 0);
		p->v[1] = read_one(e, "k2", 0);
		p->v[2] = read_one(e, "k3", 0);
		p->v[3] = read_one(e, "k4", 0);
		break;
	case svgtiny_FE_CONVOLVE_MATRIX:
		svgtiny_get_attribute(e, "edgeMode", p->mode, sizeof(p->mode));
		p->keep_alpha = svgtiny_get_attribute(e, "preserveAlpha", text,
				sizeof(text)) && strcmp(text, "true") == 0;
		read_kernel(e, p);
		break;
	case svgtiny_FE_DIFFUSE_LIGHTING:
	case svgtiny_FE_SPECULAR_LIGHTING:
		p->v[0] = read_one(e, "surfaceScale", 1);
		p->v[1] = read_one(e, p->type == svgtiny_FE_DIFFUSE_LIGHTING ?
				"diffuseConstant" : "specularConstant", 1);
		p->v[2] = read_one(e, "specularExponent", 1);
		read_light(e, p);
		break;
	case svgtiny_FE_DISPLACEMENT_MAP:
		p->in2 = read_input(e, "in2", results, count);
		p->v[0] = read_one(e, "scale", 0);
		p->n[0] = read_channel(e, "xChannelSelector");
		p->n[1] = read_channel(e, "yChannelSelector");
		break;
	case svgtiny_FE_DROP_SHADOW:
		p->v[0] = read_one(e, "dx", 2);
		p->v[1] = read_one(e, "dy", 2);
		p->v[2] = p->v[3] = 2;
		n = read_numbers(e, "stdDeviation", p->v + 2, 2);
		if (n == 1)
			p->v[3] = p->v[2];
		break;
	case svgtiny_FE_GAUSSIAN_BLUR:
		n = read_numbers(e, "stdDeviation", p->v, 2);
		if (n == 1)
			p->v[1] = p->v[0];
		svgtiny_get_attribute(e, "edgeMode", p->mode, sizeof(p->mode));
		break;
	case svgtiny_FE_IMAGE:
		read_image(e, state, p);
		break;
	case svgtiny_FE_MERGE:
		read_merge(e, p, results, count);
		break;
	case svgtiny_FE_MORPHOLOGY:
		svgtiny_get_attribute(e, "operator", p->mode, sizeof(p->mode));
		n = read_numbers(e, "radius", p->v, 2);
		if (n == 1)
			p->v[1] = p->v[0];
		break;
	case svgtiny_FE_OFFSET:
		p->v[0] = read_one(e, "dx", 0);
		p->v[1] = read_one(e, "dy", 0);
		break;
	case svgtiny_FE_TURBULENCE:
		n = read_numbers(e, "baseFrequency", p->v, 2);
		if (n == 1)
			p->v[1] = p->v[0];
		p->v[2] = read_one(e, "numOctaves", 1);
		p->v[3] = read_one(e, "seed", 0);
		p->v[4] = svgtiny_get_attribute(e, "stitchTiles", text,
				sizeof(text)) && strcmp(text, "stitch") == 0;
		svgtiny_get_attribute(e, "type", p->mode, sizeof(p->mode));
		break;
	default:
		break;
	}
}

/** Read one primitive. */
static void read_primitive(dom_element *e, const struct svgtiny_state *outer,
		bool in_box, struct svgtiny_primitive *p,
		struct result *results, int count)
{
	struct svgtiny_state state = *outer;
	const struct svgtiny_paint_value *colour;
	struct svgtiny_own own;

	svgtiny_read_style(e, &state, &own);
	colour = p->type == svgtiny_FE_DIFFUSE_LIGHTING || p->type ==
			svgtiny_FE_SPECULAR_LIGHTING ? &own.light : &own.flood;
	p->colour = colour->kind == PAINT_CURRENT ? state.colour :
			colour->colour;
	p->opacity = colour->opacity * own.flood_opacity;
	p->current = colour->kind == PAINT_CURRENT && (p->type ==
			svgtiny_FE_FLOOD || p->type ==
			svgtiny_FE_DROP_SHADOW || p->type ==
			svgtiny_FE_DIFFUSE_LIGHTING || p->type ==
			svgtiny_FE_SPECULAR_LIGHTING);
	svgtiny_end_style(&own);
	p->linear = state.filter_srgb == false;
	p->in = read_input(e, "in", results, count);
	p->in2 = svgtiny_IN_NOTHING;
	read_region(e, &state, in_box, p->part);
	read_special(e, &state, p, results, count);
	if (svgtiny_get_attribute(e, "result", results[count].name,
			sizeof(results[count].name)) == false)
		results[count].name[0] = '\0';
}

/** Tell if the units of an attribute are those of the box. */
static bool is_in_box(dom_element *e, const char *name, bool usual)
{
	char text[32];

	if (svgtiny_get_attribute(e, name, text, sizeof(text)) == false)
		return usual;
	return strcmp(text, "objectBoundingBox") == 0 ? true :
			strcmp(text, "userSpaceOnUse") == 0 ? false : usual;
}

/** Read a filter element. */
static struct svgtiny_filter *read_filter(dom_element *e,
		const struct svgtiny_state *outer)
{
	struct svgtiny_filter *f = calloc(1, sizeof(*f));
	struct result *results = calloc(PRIMITIVES_MAX, sizeof(*results));
	struct svgtiny_primitive *list;
	struct svgtiny_state state;
	dom_node *child = NULL, *next;
	int type;

	if (f == NULL || results == NULL) {
		free(f);
		free(results);
		return NULL;
	}
	svgtiny_inherit_state(&state, e, outer->parse);
	state.depth = outer->depth + 1;
	state.viewport_width = outer->viewport_width;
	state.viewport_height = outer->viewport_height;
	f->region_in_box = is_in_box(e, "filterUnits", true);
	f->primitives_in_box = is_in_box(e, "primitiveUnits", false);
	read_region(e, &state, f->region_in_box, f->region);
	dom_node_get_first_child(e, &child);
	while (child != NULL) {
		type = find_element(child, primitive_names,
				sizeof(primitive_names) /
				sizeof(*primitive_names));
		list = type >= 0 && f->count < PRIMITIVES_MAX ?
				svgtiny_grow(f->primitive, f->count,
				sizeof(*list)) : NULL;
		if (list != NULL) {
			f->primitive = list;
			memset(&list[f->count], 0, sizeof(*list));
			list[f->count].type = type;
			read_primitive((dom_element *) child, &state,
					f->primitives_in_box, &list[f->count],
					results, f->count);
			f->count++;
		}
		next = NULL;
		dom_node_get_next_sibling(child, &next);
		dom_node_unref(child);
		child = next;
	}
	free(results);
	return f;
}

/** Find a filter and read it, NULL if there is none. */
static struct svgtiny_filter *find_filter(const char *id,
		const struct svgtiny_state *state)
{
	struct svgtiny_filter *f = NULL;
	dom_element *e = svgtiny_find(state->parse, id);

	if (e == NULL)
		return NULL;
	if (svgtiny_element_type((dom_node *) e) == ELEMENT_FILTER)
		f = read_filter(e, state);
	dom_node_unref(e);
	return f;
}

/* library internal interface */
struct svgtiny_filtering *svgtiny_make_filtering(struct svgtiny_text text,
		const struct svgtiny_state *state, const float box[4])
{
	struct svgtiny_filtering *f = calloc(1, sizeof(*f));
	struct svgtiny_filter **list;
	struct svgtiny_text t;
	char id[ID_SIZE];
	size_t i;

	if (f == NULL)
		return NULL;
	f->text = malloc(text.n + 1);
	if (f->text == NULL) {
		free(f);
		return NULL;
	}
	memcpy(f->text, text.s, text.n);
	f->text[text.n] = '\0';
	memcpy(f->matrix, state->ctm, sizeof(f->matrix));
	memcpy(f->box, box, sizeof(f->box));
	f->viewport[0] = state->viewport_width;
	f->viewport[1] = state->viewport_height;
	f->font_size = state->font_size;
	f->colour = state->colour;
	for (i = 0; i + 4 < text.n; i++) {
		if (strncasecmp(text.s + i, "url(", 4) != 0)
			continue;
		t.s = text.s + i;
		t.n = text.n - i;
		list = svgtiny_grow(f->filter, f->count, sizeof(*list));
		if (list == NULL)
			break;
		f->filter = list;
		list[f->count++] = svgtiny_get_id(t, id) ? find_filter(id,
				state) : NULL;
	}
	return f;
}

/* library internal interface */
void svgtiny_free_filtering(struct svgtiny_filtering *filtering)
{
	unsigned int i;

	if (filtering == NULL)
		return;
	for (i = 0; i < filtering->count; i++)
		svgtiny_filter_free(filtering->filter[i]);
	free(filtering->filter);
	free(filtering->text);
	free(filtering);
}

/**
 * Read a filter from a drawing.
 */
struct svgtiny_filter *svgtiny_filter_create(const char *buffer, size_t size,
		const char *id)
{
	struct svgtiny_parse parse;
	struct svgtiny_state state;
	struct svgtiny_filter *f;
	dom_element *root = NULL;

	memset(&parse, 0, sizeof(parse));
	parse.diagram = svgtiny_create();
	if (parse.diagram == NULL)
		return NULL;
	if (svgtiny_read_document(buffer, size, &parse.document) !=
			svgtiny_OK) {
		svgtiny_free(parse.diagram);
		return NULL;
	}
	dom_document_get_document_element(parse.document, &root);
	if (root != NULL) {
		svgtiny_read_sheets(&parse, (dom_node *) root);
		dom_node_unref(root);
	}
	svgtiny_start_state(&state, &parse);
	f = find_filter(id, &state);
	svgtiny_free_sheets(&parse);
	dom_node_unref(parse.document);
	svgtiny_free(parse.diagram);
	return f;
}

/**
 * Free all memory used by a filter.
 */
void svgtiny_filter_free(struct svgtiny_filter *filter)
{
	struct svgtiny_primitive *p;
	unsigned int i, k;

	if (filter == NULL)
		return;
	for (i = 0; i < filter->count; i++) {
		p = &filter->primitive[i];
		for (k = 0; k < 4; k++)
			free(p->transfer[k].table);
		free(p->merge);
		free(p->values);
		free(p->href);
		if (p->drawing != NULL)
			svgtiny_free(p->drawing);
	}
	free(filter->primitive);
	free(filter);
}

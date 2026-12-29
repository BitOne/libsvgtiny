/*
 * This file is part of Libsvgtiny
 * Licensed under the MIT License,
 *                http://opensource.org/licenses/mit-license.php
 */

/**
 * \file
 * Basic shapes of CSS as paths.
 *
 * A shape is first written as path data with plain numbers, and that is then
 * read like the data of a path element.
 */

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include <dom/dom.h>

#include "svgtiny.h"
#include "svgtiny_internal.h"

/** Path data that is being written */
struct data {
	char *s;
	size_t length, size;
	bool failed;
};

/** What a shape is read with */
struct reader {
	const char *s;		/**< Rest of the text */
	const float *box;	/**< Place and size of the reference box */
	struct data data;
};

/** Add numbers and letters to path data. */
static void write_data(struct data *d, const char *format, ...)
{
	va_list list;
	char *s;
	int n;

	if (d->failed)
		return;
	if (d->size - d->length < 256) {
		s = realloc(d->s, d->size * 2 + 512);
		if (s == NULL) {
			d->failed = true;
			return;
		}
		d->s = s;
		d->size = d->size * 2 + 512;
	}
	va_start(list, format);
	n = vsnprintf(d->s + d->length, d->size - d->length, format, list);
	va_end(list);
	if (n < 0 || (size_t) n >= d->size - d->length)
		d->failed = true;
	else
		d->length += n;
}

/** Go over the spaces. */
static void skip(struct reader *r)
{
	r->s += strspn(r->s, " \t\r\n");
}

/** Go over a word if it is the next one. */
static bool word(struct reader *r, const char *name)
{
	size_t n = strlen(name);

	skip(r);
	if (strncasecmp(r->s, name, n) != 0 || (r->s[n] != '\0' &&
			strchr(" \t\r\n,)(", r->s[n]) == NULL))
		return false;
	r->s += n;
	return true;
}

/** Go over a character if it is the next one. */
static bool sign(struct reader *r, char c)
{
	skip(r);
	if (*r->s != c)
		return false;
	r->s++;
	return true;
}

/** Whether a number is the next thing. */
static bool has_number(struct reader *r)
{
	skip(r);
	return *r->s != '\0' && (strchr("+-.0123456789", *r->s) != NULL ||
			strncasecmp(r->s, "calc(", 5) == 0);
}

/** Read a number of pixels or a percentage. */
static float plain_length(struct reader *r, float whole)
{
	char *end;
	float v;

	skip(r);
	v = strtof(r->s, &end);
	if (end == r->s)
		return 0;
	if (*end == '%') {
		v *= whole / 100;
		end++;
	} else {
		while ((*end | 32) >= 'a' && (*end | 32) <= 'z')
			end++;
	}
	r->s = end;
	return v;
}

/** Read a length, or the sum of some in calc(). */
static float length(struct reader *r, float whole)
{
	float v, k;
	int depth = 1;

	skip(r);
	if (strncasecmp(r->s, "calc(", 5) != 0)
		return plain_length(r, whole);
	r->s += 5;
	for (v = 0, k = 1; ; ) {
		v += k * plain_length(r, whole);
		if (sign(r, '+'))
			k = 1;
		else if (sign(r, '-'))
			k = -1;
		else
			break;
	}
	for (; *r->s != '\0' && depth > 0; r->s++)
		depth += *r->s == '(' ? 1 : *r->s == ')' ? -1 : 0;
	return v;
}

/** Read a coordinate, a length or the name of a side. */
static float side(struct reader *r, float whole)
{
	static const struct {
		const char *name;
		float part;
	} names[] = {
		{ "left", 0 }, { "top", 0 }, { "center", .5 }, { "right", 1 },
		{ "bottom", 1 }
	};
	size_t i;

	for (i = 0; i < sizeof(names) / sizeof(*names); i++)
		if (word(r, names[i].name))
			return names[i].part * whole;
	return length(r, whole);
}

/** Read the radii of a rounded inset, and make them fit. */
static void read_radii(struct reader *r, float w, float h, float radius[4][2])
{
	const char *start = r->s;
	float k = 1, sum;
	int axis, i, count;

	for (axis = 0; axis < 2; axis++) {
		if (axis == 1 && sign(r, '/') == false)
			r->s = start;
		for (count = 0; count < 4 && has_number(r); count++)
			radius[count][axis] = fmaxf(0, length(r,
					r->box[2 + axis]));
		for (; count < 4; count++)
			radius[count][axis] = count == 0 ? 0 :
					radius[count == 3 ? 1 : 0][axis];
	}
	for (i = 0; i < 4; i++) {
		axis = i & 1;
		sum = radius[i][axis] + radius[(i + 1) & 3][axis];
		if (sum > 0)
			k = fminf(k, (axis == 0 ? w : h) / sum);
	}
	for (i = 0; i < 8; i++)
		radius[i / 2][i & 1] *= k;
}

/** Read inset(). */
static void read_inset(struct reader *r)
{
	const float *b = r->box;
	float v[4] = { 0 }, q[4][2] = { { 0 } }, w, h;
	int count;

	for (count = 0; count < 4 && has_number(r); count++)
		v[count] = length(r, count & 1 ? b[2] : b[3]);
	for (; count > 0 && count < 4; count++)
		v[count] = v[count == 3 ? 1 : 0];
	w = b[2] - v[1] - v[3];
	h = b[3] - v[0] - v[2];
	if (w <= 0 || h <= 0)
		return;
	if (word(r, "round"))
		read_radii(r, w, h, q);
	write_data(&r->data, "M%f %fh%fa%f %f 0 0 1 %f %f",
			b[0] + v[3] + q[0][0], b[1] + v[0],
			w - q[0][0] - q[1][0], q[1][0], q[1][1], q[1][0],
			q[1][1]);
	write_data(&r->data, "v%fa%f %f 0 0 1 %f %f", h - q[1][1] - q[2][1],
			q[2][0], q[2][1], -q[2][0], q[2][1]);
	write_data(&r->data, "h%fa%f %f 0 0 1 %f %f", q[2][0] + q[3][0] - w,
			q[3][0], q[3][1], -q[3][0], -q[3][1]);
	write_data(&r->data, "v%fa%f %f 0 0 1 %f %fz", q[3][1] + q[0][1] - h,
			q[0][0], q[0][1], q[0][0], -q[0][1]);
}

/** Read a radius, a is how far the first side is and b how far the other. */
static float read_radius(struct reader *r, float whole, float a, float b)
{
	if (word(r, "farthest-side"))
		return fmaxf(fabsf(a), fabsf(b));
	if (has_number(r))
		return length(r, whole);
	word(r, "closest-side");
	return fminf(fabsf(a), fabsf(b));
}

/** Read circle() or ellipse(). */
static void read_round(struct reader *r, bool circle)
{
	const float *b = r->box;
	struct reader radii = *r;
	float x = b[2] / 2, y = b[3] / 2, rx, ry;
	bool far;

	while (*r->s != '\0' && *r->s != ')' && word(r, "at") == false) {
		if (has_number(r))
			length(r, 0);
		else
			r->s += strcspn(r->s, " )");
		skip(r);
	}
	skip(r);
	if (*r->s != ')' && *r->s != '\0') {
		x = side(r, b[2]);
		y = side(r, b[3]);
	}
	if (circle) {
		far = strncasecmp(radii.s, "farthest", 8) == 0;
		rx = far ? fmaxf(fabsf(x), fabsf(b[2] - x)) :
				fminf(fabsf(x), fabsf(b[2] - x));
		ry = far ? fmaxf(fabsf(y), fabsf(b[3] - y)) :
				fminf(fabsf(y), fabsf(b[3] - y));
		rx = ry = read_radius(&radii, hypotf(b[2], b[3]) / sqrtf(2),
				rx, ry);
	} else {
		rx = read_radius(&radii, b[2], x, b[2] - x);
		ry = read_radius(&radii, b[3], y, b[3] - y);
	}
	if (rx <= 0 || ry <= 0)
		return;
	write_data(&r->data, "M%f %fa%f %f 0 0 1 %f %fa%f %f 0 0 1 %f %f",
			b[0] + x - rx, b[1] + y, rx, ry, rx, -ry, rx, ry, rx,
			ry);
	write_data(&r->data, "a%f %f 0 0 1 %f %fa%f %f 0 0 1 %f %fz", rx, ry,
			-rx, ry, rx, ry, -rx, -ry);
}

/** Read polygon(). */
static void read_polygon(struct reader *r)
{
	const char *command = "M";
	float x, y;

	while (sign(r, ','), has_number(r)) {
		x = r->box[0] + length(r, r->box[2]);
		y = r->box[1] + length(r, r->box[3]);
		write_data(&r->data, "%s%f %f", command, x, y);
		command = "L";
	}
	if (*command == 'L')
		write_data(&r->data, "z");
}

/** Read a control point, relative to the start or the end of the curve. */
static void read_control(struct reader *r, bool to, const float start[2],
		const float end[2], float out[2])
{
	const float *from = to ? r->box : start;

	out[0] = side(r, r->box[2]);
	out[1] = side(r, r->box[3]);
	if (word(r, "from"))
		from = word(r, "start") ? start : word(r, "end") ? end :
				(word(r, "origin"), r->box);
	out[0] += from[0];
	out[1] += from[1];
}

/** Read shape(). */
static void read_commands(struct reader *r)
{
	static const char *const names[] = { "close", "move", "line", "hline",
		"vline", "curve", "smooth", "arc" };
	const float *b = r->box;
	float now[2], first[2], to[2], c[2], e[2], rx, ry, angle;
	bool from_box, two, clockwise, large;
	int i;

	word(r, "from");
	now[0] = first[0] = b[0] + side(r, b[2]);
	now[1] = first[1] = b[1] + side(r, b[3]);
	write_data(&r->data, "M%f %f", now[0], now[1]);
	while (sign(r, ',')) {
		for (i = 0; i < 8 && word(r, names[i]) == false; i++)
			;
		if (i == 8)
			return;
		if (i == 0) {
			write_data(&r->data, "z");
			memcpy(now, first, sizeof(now));
			continue;
		}
		from_box = word(r, "to");
		if (from_box == false)
			word(r, "by");
		memcpy(to, now, sizeof(to));
		if (i != 4)
			to[0] = (from_box ? b[0] : now[0]) + side(r, b[2]);
		if (i != 3)
			to[1] = (from_box ? b[1] : now[1]) + side(r, b[3]);
		if (i < 5) {
			write_data(&r->data, "%c%f %f", i == 1 ? 'M' : 'L',
					to[0], to[1]);
			if (i == 1)
				memcpy(first, to, sizeof(first));
		} else if (i < 7) {
			two = word(r, "with");
			if (two)
				read_control(r, from_box, now, to, c);
			if (i == 6) {
				if (two)
					write_data(&r->data, "S%f %f", c[0],
							c[1]);
				else
					write_data(&r->data, "T");
			} else if (sign(r, '/')) {
				read_control(r, from_box, now, to, e);
				write_data(&r->data, "C%f %f %f %f", c[0],
						c[1], e[0], e[1]);
			} else {
				write_data(&r->data, "Q%f %f", c[0], c[1]);
			}
			write_data(&r->data, " %f %f", to[0], to[1]);
		} else {
			word(r, "of");
			rx = length(r, hypotf(b[2], b[3]) / sqrtf(2));
			ry = rx;
			if (has_number(r)) {
				ry = length(r, b[3]);
			}
			clockwise = word(r, "cw");
			large = word(r, "large");
			angle = word(r, "rotate") ? length(r, 0) : 0;
			write_data(&r->data, "A%f %f %f %d %d %f %f",
					fabsf(rx), fabsf(ry), angle, large,
					clockwise, to[0], to[1]);
		}
		memcpy(now, to, sizeof(now));
	}
}

/** Read the text of path() and move it to the box. */
static float *read_path(struct reader *r, unsigned int *n)
{
	const char *end;
	float *p = NULL;
	unsigned int i = 0, k, points;

	sign(r, ',');
	if (sign(r, '"') == false)
		return NULL;
	end = strchr(r->s, '"');
	if (end == NULL || svgtiny_parse_path_data(r->s, end - r->s, &p, n) !=
			svgtiny_OK)
		return NULL;
	while (i < *n) {
		points = p[i] == svgtiny_PATH_CLOSE ? 0 :
				p[i] == svgtiny_PATH_BEZIER ? 3 : 1;
		for (k = 0, i++; k < points; k++, i += 2) {
			p[i] += r->box[0];
			p[i + 1] += r->box[1];
		}
	}
	return p;
}

/**
 * Make the path of a basic shape of CSS.
 *
 * \param text      the shape, with lengths in pixels, percentages or calc()
 *                  with a sum of them
 * \param box       place and size of the reference box
 * \param length    set to the number of elements of the path
 * \param even_odd  set to whether the path is filled with the even-odd rule
 * \return the path for the caller to free, NULL if it is empty
 */
float *svgtiny_shape_path(const char *text, const float box[4],
		unsigned int *length, int *even_odd)
{
	struct reader r = { .s = text, .box = box };
	float *p = NULL;
	char name[16];
	size_t n;

	*length = 0;
	*even_odd = 0;
	skip(&r);
	n = strcspn(r.s, "( ");
	if (r.s[n] != '(' || n >= sizeof(name)) {
		write_data(&r.data, "M%f %fh%fv%fh%fz", box[0], box[1], box[2],
				box[3], -box[2]);
	} else {
		memcpy(name, r.s, n);
		name[n] = '\0';
		r.s += n + 1;
		*even_odd = word(&r, "evenodd");
		word(&r, "nonzero");
		if (strcasecmp(name, "inset") == 0)
			read_inset(&r);
		else if (strcasecmp(name, "circle") == 0 ||
				strcasecmp(name, "ellipse") == 0)
			read_round(&r, (name[0] | 32) == 'c');
		else if (strcasecmp(name, "polygon") == 0)
			read_polygon(&r);
		else if (strcasecmp(name, "shape") == 0)
			read_commands(&r);
		else if (strcasecmp(name, "path") == 0)
			return read_path(&r, length);
	}
	if (r.data.s != NULL && r.data.failed == false &&
			svgtiny_parse_path_data(r.data.s, r.data.length, &p,
			length) != svgtiny_OK)
		p = NULL;
	free(r.data.s);
	return p;
}

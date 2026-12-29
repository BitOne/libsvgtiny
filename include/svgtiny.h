/*
 * This file is part of Libsvgtiny
 * Licensed under the MIT License,
 *                http://opensource.org/licenses/mit-license.php
 * Copyright 2008 James Bursa <james@semichrome.net>
 */

#ifndef SVGTINY_H
#define SVGTINY_H

#include <stddef.h>
#include <stdint.h>

typedef int svgtiny_colour;
#define svgtiny_TRANSPARENT 0x1000000
#ifdef __riscos__
#define svgtiny_RGB(r, g, b) ((b) << 16 | (g) << 8 | (r))
#define svgtiny_RED(c) ((c) & 0xff)
#define svgtiny_GREEN(c) (((c) >> 8) & 0xff)
#define svgtiny_BLUE(c) (((c) >> 16) & 0xff)
#else
#define svgtiny_RGB(r, g, b) ((r) << 16 | (g) << 8 | (b))
#define svgtiny_RED(c) (((c) >> 16) & 0xff)
#define svgtiny_GREEN(c) (((c) >> 8) & 0xff)
#define svgtiny_BLUE(c) ((c) & 0xff)
#endif

/** Value for the places in lists below when there is nothing */
#define svgtiny_NONE (-1)

/** Kinds of paint that are not one colour */
enum svgtiny_paint_type {
	svgtiny_PAINT_LINEAR,
	svgtiny_PAINT_RADIAL,
	svgtiny_PAINT_PATTERN
};

/** Colour at a place of a gradient */
struct svgtiny_stop {
	float offset;	/**< From 0 to 1, never decreasing */
	svgtiny_colour color;
	float opacity;
};

/** Gradient or pattern */
struct svgtiny_paint {
	enum svgtiny_paint_type type;
	/** Matrix from the space of the paint to that of the path */
	float matrix[6];
	/** Ends of the line, or centre of the circle and focus */
	float x1, y1, x2, y2;
	float r, focus_r;
	int spread;	/**< 0: pad, 1: reflect, 2: repeat */
	struct svgtiny_stop *stop;
	unsigned int stop_count;
	/** Drawing that a pattern repeats, its size is the size of the tile */
	struct svgtiny_diagram *tile;
	float width, height;
	/** For the owner of the diagram: the tile as pixels, freed with the
	 * diagram */
	uint32_t *pixels;
	int columns, rows;
	/** Element that it was made from and the box of the shape, only to find
	 * it again while the document is read */
	const void *server;
	float box[4];
};

/** Path that is a part of a clipping shape, in the space of the diagram */
struct svgtiny_clip_path {
	float *path;
	unsigned int path_length;
	int even_odd;
};

/** Shape that hides what is outside of all of its paths */
struct svgtiny_clip {
	int outer;	/**< Clip that applies too, or svgtiny_NONE */
	struct svgtiny_clip_path *part;
	unsigned int part_count;
};

/** Kinds of filter primitives */
enum svgtiny_primitive_type {
	svgtiny_FE_BLEND,
	svgtiny_FE_COLOR_MATRIX,
	svgtiny_FE_COMPONENT_TRANSFER,
	svgtiny_FE_COMPOSITE,
	svgtiny_FE_CONVOLVE_MATRIX,
	svgtiny_FE_DIFFUSE_LIGHTING,
	svgtiny_FE_DISPLACEMENT_MAP,
	svgtiny_FE_DROP_SHADOW,
	svgtiny_FE_FLOOD,
	svgtiny_FE_GAUSSIAN_BLUR,
	svgtiny_FE_IMAGE,
	svgtiny_FE_MERGE,
	svgtiny_FE_MORPHOLOGY,
	svgtiny_FE_OFFSET,
	svgtiny_FE_SPECULAR_LIGHTING,
	svgtiny_FE_TILE,
	svgtiny_FE_TURBULENCE
};

/** Inputs of primitives that are not the result of another one */
enum {
	svgtiny_IN_GRAPHIC = -1,
	svgtiny_IN_ALPHA = -2,
	svgtiny_IN_NOTHING = -3
};

/** Length of a filter, unset, or a part of something */
struct svgtiny_filter_length {
	enum {
		svgtiny_LENGTH_UNSET,
		svgtiny_LENGTH_USER,	/**< in user space */
		svgtiny_LENGTH_PART	/**< 1 is the whole width or height */
	} kind;
	float v;
};

/** Function for one part of the colours */
struct svgtiny_transfer {
	char type;	/**< i, t, d, l or g: first letter of the name */
	float slope, intercept, amplitude, exponent, offset;
	float *table;
	unsigned int count;
};

/** Filter primitive */
struct svgtiny_primitive {
	enum svgtiny_primitive_type type;
	/** Places of results before this one, or svgtiny_IN_... */
	int in, in2;
	int *merge;
	unsigned int merge_count;
	/** x, y, width and height */
	struct svgtiny_filter_length part[4];
	int linear;		/**< Works with linear colours */
	char mode[16];		/**< Mode, operator, type or edge mode */
	svgtiny_colour colour;	/**< For flood and light */
	float opacity;
	int current;		/**< It uses the colour of the text */
	/**
	 * Numbers. Blend: none. Composite: k1 to k4. Convolve: divisor, bias.
	 * Light: surface scale, constant, exponent, then the kind of the light
	 * (0 for none, d, p or s), then its attributes in the order of the
	 * specification. Displacement: scale. Shadow: dx, dy, deviations.
	 * Blur: deviations. Morphology: radii. Offset: dx, dy. Turbulence:
	 * frequencies, octaves, seed, whether to stitch.
	 */
	float v[16];
	/** Convolve: order and target. Displacement: channels, 0 to 3. */
	int n[4];
	int keep_alpha;
	float *values;		/**< Colour matrix or kernel */
	unsigned int value_count;
	struct svgtiny_transfer transfer[4];
	char *href;		/**< Image, or NULL */
	/** Element that an image refers to, in its user space */
	struct svgtiny_diagram *drawing;
	char ratio[32];		/**< preserveAspectRatio */
};

/** Filter element */
struct svgtiny_filter {
	struct svgtiny_filter_length region[4];
	int region_in_box;	/**< Units are parts of the box */
	int primitives_in_box;
	struct svgtiny_primitive *primitive;
	unsigned int count;
};

/** Filters of a group of shapes */
struct svgtiny_filtering {
	char *text;		/**< Value of the filter property */
	float matrix[6];	/**< From user space to the diagram */
	float box[4];		/**< x, y, width and height of the shapes */
	float viewport[2];
	float font_size;
	svgtiny_colour colour;
	/** Filters for each url() in the text, NULL for one that is not there */
	struct svgtiny_filter **filter;
	unsigned int count;
};

/** Kinds of fonts for text */
enum svgtiny_family {
	svgtiny_SANS_SERIF,
	svgtiny_SERIF,
	svgtiny_MONOSPACE
};

/** Path, text or group of the shapes after it */
struct svgtiny_shape {
	float *path;
	unsigned int path_length;
	/** Matrix from the space of the path to the diagram. The width of the
	 * stroke and the dashes are in the space of the path. */
	float matrix[6];

	/** Text or NULL. Its place and size are in the space of the diagram. */
	char *text;
	float text_x, text_y, text_size;
	int text_anchor;	/**< 0: start, 1: middle, 2: end */
	/** The place is relative to the end of the text of the last shape */
	int text_follows;
	int text_bold, text_italic;
	enum svgtiny_family text_family;

	/** Number of the next shapes that are drawn as one picture, which is
	 * then mixed with what is below. 0 for a path or a text. */
	unsigned int group;
	float group_opacity;
	/** Drawing that hides parts of the group, or NULL. */
	struct svgtiny_diagram *mask;
	int mask_alpha;		/**< Its opacity counts, not its light */
	struct svgtiny_filtering *filtering;	/**< Filters or NULL */
	/** Blend mode of the group, empty if it is only put over the rest */
	char blend[16];

	svgtiny_colour fill;
	svgtiny_colour stroke;
	int fill_paint, stroke_paint;	/**< Places in the list of paints */
	int clip;			/**< Place in the list of clips */
	float stroke_width;
	float fill_opacity, stroke_opacity;
	/** Rule for the fill and shape of the ends and joins of strokes */
	int even_odd, round_end, square_end, round_join, bevel_join;
	float miter_limit;
	float *dash;
	unsigned int dash_count;
	float dash_start;
};

struct svgtiny_diagram {
	int width, height;

	/** Set before parsing to fill the viewport with the drawing */
	int fit;
	/** Size that the root element asks for, 0 if it has none */
	float own_width, own_height;
	/** Width divided by height, 0 if there is none */
	float ratio;

	struct svgtiny_shape *shape;
	unsigned int shape_count;
	struct svgtiny_paint *paint;
	unsigned int paint_count;
	struct svgtiny_clip *clip;
	unsigned int clip_count;

	unsigned short error_line;
	const char *error_message;
};

typedef enum {
	svgtiny_OK,
	svgtiny_OUT_OF_MEMORY,
	svgtiny_LIBDOM_ERROR,
	svgtiny_NOT_SVG,
	svgtiny_SVG_ERROR
} svgtiny_code;

enum {
	svgtiny_PATH_MOVE,
	svgtiny_PATH_CLOSE,
	svgtiny_PATH_LINE,
	svgtiny_PATH_BEZIER
};

struct svgtiny_named_color {
	const char *name;
	svgtiny_colour color;
};


struct svgtiny_diagram *svgtiny_create(void);
svgtiny_code svgtiny_parse(struct svgtiny_diagram *diagram,
		const char *buffer, size_t size, const char *url,
		int width, int height);
void svgtiny_free(struct svgtiny_diagram *svg);

/**
 * Read a filter from a drawing.
 *
 * \param buffer  text of the drawing
 * \param size    length of the text
 * \param id      name of the filter element
 * \return the filter, or NULL if there is no such filter
 */
struct svgtiny_filter *svgtiny_filter_create(const char *buffer, size_t size,
		const char *id);
float *svgtiny_shape_path(const char *text, const float box[4],
		unsigned int *length, int *even_odd);
void svgtiny_filter_free(struct svgtiny_filter *filter);

#endif

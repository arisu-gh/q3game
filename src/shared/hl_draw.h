// 2D helpers shared by the HUD and menus. Coordinates are in a 480 unit tall
// space whose width follows the screen aspect, so nothing stretches.
#include "hl_font.h"

static float		scr_scale = 1;
static float		scr_w = 640;
static qhandle_t	shd_white, shd_body, shd_head, shd_grad;

static vec4_t colWhite = { 1, 1, 1, 1 };
static vec4_t colText = { 0.86f, 0.85f, 0.79f, 1 };
static vec4_t colTitle = { 0.93f, 0.91f, 0.83f, 1 };
static vec4_t colDim = { 0.66f, 0.65f, 0.56f, 1 };
static vec4_t colOlive = { 0.73f, 0.65f, 0.36f, 1 };
static vec4_t colYellow = { 0.96f, 0.83f, 0.37f, 1 };
static vec4_t colBar = { 0.69f, 0.58f, 0.24f, 0.85f };
static vec4_t colPick = { 0.43f, 0.38f, 0.19f, 1 };
static vec4_t colGreen = { 0.62f, 0.82f, 0.48f, 1 };
static vec4_t colRed = { 1.0f, 0.45f, 0.36f, 1 };
static vec4_t colPanel = { 0.02f, 0.025f, 0.015f, 0.76f };
static vec4_t colBlack = { 0.02f, 0.02f, 0.015f, 1 };
static vec4_t colLine = { 0.36f, 0.35f, 0.24f, 1 };

static void Draw_Init( int vidWidth, int vidHeight ) {
	scr_scale = vidHeight / 480.0f;
	scr_w = vidWidth / scr_scale;
	shd_white = trap_R_RegisterShaderNoMip( "white" );
	shd_body = trap_R_RegisterShaderNoMip( "gfx/font/body" );
	shd_head = trap_R_RegisterShaderNoMip( "gfx/font/head" );
	shd_grad = trap_R_RegisterShaderNoMip( "gfx/menu/grad" );
}

static void Draw_Part( float x, float y, float w, float h, float s1, float t1, float s2, float t2, qhandle_t shader ) {
	trap_R_DrawStretchPic( x * scr_scale, y * scr_scale, w * scr_scale, h * scr_scale, s1, t1, s2, t2, shader );
}

static void Draw_Pic( float x, float y, float w, float h, qhandle_t shader ) {
	Draw_Part( x, y, w, h, 0, 0, 1, 1, shader );
}

static void Draw_Tinted( float x, float y, float w, float h, qhandle_t shader, const float *color ) {
	trap_R_SetColor( color );
	Draw_Pic( x, y, w, h, shader );
	trap_R_SetColor( NULL );
}

static void Draw_Rect( float x, float y, float w, float h, const float *color ) {
	Draw_Tinted( x, y, w, h, shd_white, color );
}

// solid at the left edge, gone at the right (or the other way round)
static void Draw_Grad( float x, float y, float w, float h, const float *color, qboolean flip ) {
	trap_R_SetColor( color );
	Draw_Part( x, y, w, h, flip ? 1 : 0.004f, 0, flip ? 0.004f : 1, 1, shd_grad );
	trap_R_SetColor( NULL );
}

static float Draw_Measure( const char *s, float size, const unsigned char *widths, float spacing ) {
	float	w = 0;
	int		ch;

	while ( *s ) {
		if ( Q_IsColorString( s ) ) {
			s += 2;
			continue;
		}
		ch = *s++ & 127;
		if ( ch >= 32 ) {
			w += widths[ch - 32] * size / 48.0f + spacing;
		}
	}
	return w;
}

// size is the font size in screen units; y is the top of the line
static void Draw_Font( float x, float y, float size, const float *color, const char *s, int align,
					qhandle_t shader, const unsigned char *widths, float spacing ) {
	const char	*p;
	float		cx, off, k, s1, t1;
	int			pass, ch;
	vec4_t		c;

	if ( align ) {
		x -= Draw_Measure( s, size, widths, spacing ) / ( align == 1 ? 2 : 1 );
	}
	k = size / 48.0f;
	for ( pass = 0 ; pass < 2 ; pass++ ) {
		off = pass ? 0 : size * 0.06f + 0.3f;
		c[0] = pass ? color[0] : 0;
		c[1] = pass ? color[1] : 0;
		c[2] = pass ? color[2] : 0;
		c[3] = pass ? color[3] : color[3] * 0.75f;
		trap_R_SetColor( c );
		cx = x + off;
		for ( p = s ; *p ; p++ ) {
			if ( Q_IsColorString( p ) ) {
				if ( pass ) {
					const float	*cc = p[1] == '1' ? colRed : p[1] == '2' ? colGreen : p[1] == '3' ? colYellow
						: p[1] == '4' ? colGreen : color;
					vec4_t		t;

					t[0] = cc[0];
					t[1] = cc[1];
					t[2] = cc[2];
					t[3] = color[3];
					trap_R_SetColor( t );
				}
				p++;
				continue;
			}
			ch = *p & 127;
			if ( ch < 32 ) {
				continue;
			}
			if ( ch != ' ' ) {
				s1 = ( ( ch - 32 ) & 15 ) / 16.0f;
				t1 = ( ( ch - 32 ) >> 4 ) / 8.0f;
				Draw_Part( cx - 8 * k, y + off - 2 * k, 64 * k, 64 * k, s1, t1, s1 + 1 / 16.0f, t1 + 1 / 8.0f, shader );
			}
			cx += widths[ch - 32] * k + spacing;
		}
	}
	trap_R_SetColor( NULL );
}

// align: 0 left, 1 center, 2 right
static void Draw_Text( float x, float y, float size, const float *color, const char *s, int align ) {
	Draw_Font( x, y, size, color, s, align, shd_body, font_body_w, 0 );
}

static void Draw_Head( float x, float y, float size, const float *color, const char *s, int align ) {
	Draw_Font( x, y, size, color, s, align, shd_head, font_head_w, size * 0.03f );
}

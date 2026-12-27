// 2D helpers shared by the HUD and menus. Coordinates are in a 480 unit tall
// space whose width follows the screen aspect, so nothing stretches.
static float		scr_scale = 1;
static float		scr_w = 640;
static qhandle_t	shd_white, shd_font;

static vec4_t colWhite = { 1, 1, 1, 1 };
static vec4_t colDim = { 0.72f, 0.75f, 0.72f, 1 };
static vec4_t colAccent = { 1.0f, 0.72f, 0.22f, 1 };
static vec4_t colRed = { 0.95f, 0.25f, 0.2f, 1 };
static vec4_t colBlue = { 0.3f, 0.6f, 1.0f, 1 };
static vec4_t colShadow = { 0, 0, 0, 0.75f };
static vec4_t colPanel = { 0.04f, 0.05f, 0.06f, 0.72f };

static void Draw_Init( int vidWidth, int vidHeight ) {
	scr_scale = vidHeight / 480.0f;
	scr_w = vidWidth / scr_scale;
	shd_white = trap_R_RegisterShaderNoMip( "white" );
	shd_font = trap_R_RegisterShaderNoMip( "gfx/2d/bigchars" );
}

static void Draw_Pic( float x, float y, float w, float h, qhandle_t shader ) {
	trap_R_DrawStretchPic( x * scr_scale, y * scr_scale, w * scr_scale, h * scr_scale, 0, 0, 1, 1, shader );
}

static void Draw_Rect( float x, float y, float w, float h, const float *color ) {
	trap_R_SetColor( color );
	Draw_Pic( x, y, w, h, shd_white );
	trap_R_SetColor( NULL );
}

static int Draw_Len( const char *s ) {
	int		n = 0;

	while ( *s ) {
		if ( Q_IsColorString( s ) ) {
			s += 2;
			continue;
		}
		s++;
		n++;
	}
	return n;
}

static float Draw_Width( const char *s, float size ) {
	return Draw_Len( s ) * size * 0.62f;
}

// align: 0 left, 1 center, 2 right
static void Draw_Text( float x, float y, float size, const float *color, const char *s, int align ) {
	const char	*p;
	float		cx, sx, sy, fcol, frow;
	int			pass, ch;
	vec4_t		c;

	if ( align == 1 ) {
		x -= Draw_Width( s, size ) / 2;
	} else if ( align == 2 ) {
		x -= Draw_Width( s, size );
	}
	for ( pass = 0 ; pass < 2 ; pass++ ) {
		cx = x + ( pass ? 0 : size * 0.09f );
		sy = y + ( pass ? 0 : size * 0.09f );
		c[0] = pass ? color[0] : 0;
		c[1] = pass ? color[1] : 0;
		c[2] = pass ? color[2] : 0;
		c[3] = pass ? color[3] : color[3] * 0.7f;
		trap_R_SetColor( c );
		for ( p = s ; *p ; p++ ) {
			if ( Q_IsColorString( p ) ) {
				p++;
				continue;
			}
			ch = *p & 127;
			if ( ch != ' ' ) {
				fcol = ( ch & 15 ) * 0.0625f;
				frow = ( ch >> 4 ) * 0.0625f;
				sx = cx - size * 0.19f;
				trap_R_DrawStretchPic( sx * scr_scale, sy * scr_scale, size * scr_scale, size * scr_scale,
					fcol, frow, fcol + 0.0625f, frow + 0.0625f, shd_font );
			}
			cx += size * 0.62f;
		}
	}
	trap_R_SetColor( NULL );
}

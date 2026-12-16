#include "type.h"

/* Original five-column face. Snap horizontal strokes to full rows. Keep
 * fractional coverage in X so thin strokes don't merge on a narrow pane. */
static const uint8_t glyph[128][7] = {
    ['A']={14,17,17,31,17,17,17}, ['B']={30,17,17,30,17,17,30},
    ['C']={15,16,16,16,16,16,15}, ['D']={30,17,17,17,17,17,30},
    ['E']={31,16,16,30,16,16,31}, ['F']={31,16,16,30,16,16,16},
    ['G']={15,16,16,19,17,17,15}, ['H']={17,17,17,31,17,17,17},
    ['I']={14,4,4,4,4,4,14},      ['J']={7,2,2,2,2,18,12},
    ['K']={17,18,20,24,20,18,17}, ['L']={16,16,16,16,16,16,31},
    ['M']={17,27,21,21,17,17,17}, ['N']={17,25,25,21,19,19,17},
    ['O']={14,17,17,17,17,17,14}, ['P']={30,17,17,30,16,16,16},
    ['Q']={14,17,17,17,21,18,13}, ['R']={30,17,17,30,20,18,17},
    ['S']={15,16,16,14,1,1,30},   ['T']={31,4,4,4,4,4,4},
    ['U']={17,17,17,17,17,17,14}, ['V']={17,17,17,17,17,10,4},
    ['W']={17,17,17,21,21,21,10}, ['X']={17,17,10,4,10,17,17},
    ['Y']={17,17,10,4,4,4,4},     ['Z']={31,1,2,4,8,16,31},
    ['0']={14,17,17,17,17,17,14}, ['1']={4,12,4,4,4,4,14},
    ['2']={30,1,1,14,16,16,31},   ['3']={30,1,1,14,1,1,30},
    ['4']={2,6,10,18,31,2,2},     ['5']={31,16,16,30,1,1,30},
    ['6']={14,16,16,30,17,17,14}, ['7']={31,1,2,4,8,8,8},
    ['8']={14,17,17,14,17,17,14}, ['9']={14,17,17,15,1,1,14},
    [':']={0,0,4,0,0,4,0},        ['.']={0,0,0,0,0,0,4},
    ['-']={0,0,0,14,0,0,0},       ['+']={0,4,4,31,4,4,0},
    ['/']={1,1,2,4,8,16,16},      ['%']={17,1,2,4,8,16,17},
    ['<']={2,4,8,16,8,4,2},       ['>']={8,4,2,1,2,4,8},
    ['!']={4,4,4,4,4,0,4},        ['?']={14,17,1,6,4,0,4},
    ['#']={10,10,31,10,31,10,10}, ['=']={0,0,31,0,31,0,0},
    ['\'']={4,4,0,0,0,0,0},      [',']={0,0,0,0,0,4,8}
};

static int columns(char c)
{
    if (c == ' ') return 4;
    if (c == ':' || c == '.' || c == '!' || c == ',' || c == '\'') return 3;
    if (c == 'I' || c == 'i' || c == '-') return 5;
    return 6;
}

float text_width(const char *str, float h)
{
    int w = 0;
    for (; *str; ++str) w += columns(*str);
    return w * h * .133f;
}

static unsigned character(char c)
{
    unsigned ch = (unsigned char)c;
    if (ch >= 'a' && ch <= 'z') ch -= 'a'-'A';
    return ch > 127 ? '?' : ch;
}

/* Lettering on the gate lives in the scene, with the same depth test
 * as the rest of the gantry. Don't show individual strokes at distance. */
void sign_text(Point base, float height, const char *str, Color ink, Color color)
{
    if (base.z < 1) return;
    float pixels = height*V.focal/base.z;
    if (pixels < 6.5f) return;
    color = mix(ink,color,(pixels-6.5f)*.4f);
    float x = -.5f*text_width(str,height);
    float dx = .133f*height, dy = height/7;
    for (; *str; ++str) {
        int advance = columns(*str);
        float left = x - (6-advance)*.5f*dx;
        const uint8_t *g = glyph[character(*str)];
        for (int j=0; j<7; ++j) {
            for (int i=0; i<5; ++i) {
                if (!(g[j] & (16u>>i))) continue;
                Point p = offset(base,left+(i+.5f)*dx,(6-j)*dy,0);
                panel3(p,dx,dy,color);
            }
        }
        x += advance*dx;
    }
}

void label(float x, float y, float h, const char *str, Color color, int style)
{
    float u = h * .133f;
    if ((style & 3) == CENTER) x -= text_width(str,h)*.5f;
    if ((style & 3) == RIGHT) x -= text_width(str,h);
    float heavy = style & BOLD ? u*.24f : 0;
    y = roundf(y);
    int rows[8];
    for (int i=0; i<=7; ++i) rows[i] = (int)roundf(y+h*i/7.f);
    for (; *str; ++str) {
        unsigned ch = character(*str);
        int advance = columns(*str);
        float left = x - (6-advance)*.5f*u;
        for (int j=0; j<7; ++j) {
            unsigned row = glyph[ch][j];
            if (!row) continue;
            float slant = style & ITALIC ? (6-j)*u*.21f : 0;
            for (int i=0; i<5; ) {
                if (!(row & (16u >> i))) { ++i; continue; }
                int start = i;
                while (i<5 && (row & (16u >> i))) ++i;
                float a = left + slant + start*u;
                float w = (i-start)*u + heavy;
                rect(a, rows[j], fmaxf(1,w), rows[j+1]-rows[j],color,1);
            }
        }
        x += advance*u;
    }
}

/* Outlines on a twelve by fourteen grid. The two-tone mark is drawn
 * directly at display size, with a raked baseline and clipped corners.
 * Each pair is an (x,y) vertex with A = 0, B = 1, ..., O = 14. */
typedef struct { float x,y,scale; } Pen;

static void shape(Pen p, const char *points, Color color)
{
    float x[32], y[32];
    size_t count = 0;
    for (; *points && count < 32; points += 2) {
        float a = points[0]-'A', b = points[1]-'A';
        x[count] = p.x + (a+(14-b)*.25f)*p.scale;
        y[count++] = p.y+b*p.scale;
    }
    sr_fill_polygon(&V.canvas,x,y,count,color,1);
}

static void initials(Pen p, const char *word, Color ink, Color cut)
{
    for (; *word; ++word, p.x += 13*p.scale) {
        switch (*word) {
        case 'P':
            shape(p,"AAKAMCMIKKEKEOAO",ink);
            shape(p,"EEIEIGEG",cut);
            break;
        case 'L': shape(p,"AAEAEKMKMOAO",ink); break;
        case 'E': shape(p,"AAMAMEEEEFKFKIEIEKMKMOAO",ink); break;
        case 'B':
            shape(p,"AAKAMCMFLHMIMMKOAO",ink);
            shape(p,"EDIDIFEF",cut);
            shape(p,"EJIJILEL",cut);
            break;
        case 'D':
            shape(p,"AAJAMDMLJOAO",ink);
            shape(p,"EEHEIFIJHKEK",cut);
            break;
        case 'R':
            shape(p,"AAKAMCMHKJMOHOFKEKEOAO",ink);
            shape(p,"EEIEIGEG",cut);
            break;
        case 'I': shape(p,"AAEAEOAO",ink); p.x -= 8*p.scale; break;
        case 'V': shape(p,"AAEAEIGKIIIAMAMJIOEOAJ",ink); break;
        }
    }
}

void wordmark(float x, float y, float width)
{
    float u = width/73;
    Pen p = {x+4*u,y,u};
    for (int i=0; i<3; ++i) {
        float yy = y + (1+i*4.6f)*u, xx = x + (59-i*1.1f)*u;
        poly(xx,yy,xx+15*u,yy,xx+14.1f*u,yy+3.45f*u,xx-.9f*u,yy+3.45f*u,
             i==0 ? 0xffda55 : i==1 ? 0xff8645 : 0xfd4255,1);
    }
    Color navy = 0x10182e;
    initials((Pen){p.x,p.y+1.1f*u,u},"PLEB",0x438693,navy);
    initials(p,"PLEB",0xfff5df,navy);
    p = (Pen){x,y+16.1f*u,u};
    initials((Pen){p.x,p.y+1.55f*u,u},"DRIVER",0xa53251,navy);
    initials(p,"DRIVER",0xff8442,navy);
    sr_canvas_set_clip(&V.canvas,0,0,V.w,(int)(p.y+7*u));
    initials(p,"DRIVER",0xffd54f,navy);
    sr_canvas_reset_clip(&V.canvas);
}

#pragma once

#include "LcdFontA00.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

/*
 * A 1-bit dot buffer for an emulated LCD, with text drawn from a 5x8 dot font. No JUCE:
 * the editor paints the buffer, and a standalone test program can dump it to an image.
 *
 * Two panel kinds share it:
 *  - Character LCD (S9500, 40x2): the buffer holds only the dots inside character cells,
 *    5 dots per column of text and 8 per row; the painter adds the gaps between cells.
 *  - Graphic LCD (S10000, 240x64): every dot is addressable and text sits in 6x8 cells
 *    (5 dots of glyph plus 1 dot of spacing), giving 40 columns by 8 rows.
 */
namespace lcd
{
    class PixelLcd
    {
    public:
        PixelLcd (int widthDots, int heightDots)
            : w (widthDots), h (heightDots), dots (static_cast<size_t> (widthDots * heightDots), 0) {}

        int width() const noexcept  { return w; }
        int height() const noexcept { return h; }

        void clear() { std::fill (dots.begin(), dots.end(), std::uint8_t (0)); }

        bool get (int x, int y) const noexcept
        {
            return x >= 0 && y >= 0 && x < w && y < h && dots[static_cast<size_t> (y * w + x)] != 0;
        }

        void set (int x, int y, bool on = true) noexcept
        {
            if (x >= 0 && y >= 0 && x < w && y < h)
                dots[static_cast<size_t> (y * w + x)] = on ? 1 : 0;
        }

        void fillRect (int x, int y, int rw, int rh, bool on = true) noexcept
        {
            for (int yy = y; yy < y + rh; ++yy)
                for (int xx = x; xx < x + rw; ++xx)
                    set (xx, yy, on);
        }

        void invertRect (int x, int y, int rw, int rh) noexcept
        {
            for (int yy = y; yy < y + rh; ++yy)
                for (int xx = x; xx < x + rw; ++xx)
                    set (xx, yy, ! get (xx, yy));
        }

        void hline (int x0, int x1, int y) noexcept { for (int x = std::min (x0, x1); x <= std::max (x0, x1); ++x) set (x, y); }
        void vline (int x, int y0, int y1) noexcept { for (int y = std::min (y0, y1); y <= std::max (y0, y1); ++y) set (x, y); }

        void rect (int x, int y, int rw, int rh) noexcept
        {
            hline (x, x + rw - 1, y);
            hline (x, x + rw - 1, y + rh - 1);
            vline (x, y, y + rh - 1);
            vline (x + rw - 1, y, y + rh - 1);
        }

        /** Bresenham line between two dots. */
        void line (int x0, int y0, int x1, int y1) noexcept
        {
            const int dx = std::abs (x1 - x0), sx = x0 < x1 ? 1 : -1;
            const int dy = -std::abs (y1 - y0), sy = y0 < y1 ? 1 : -1;
            int err = dx + dy;
            for (;;)
            {
                set (x0, y0);
                if (x0 == x1 && y0 == y1) break;
                const int e2 = 2 * err;
                if (e2 >= dy) { err += dy; x0 += sx; }
                if (e2 <= dx) { err += dx; y0 += sy; }
            }
        }

        /** The 8 rows of a 5-dot glyph, bit 4 leftmost. Characters outside 0x20-0x7F draw as blank. */
        const std::uint8_t* glyph (char c) const noexcept
        {
            static constexpr std::uint8_t blank[8] {};
            const int code = static_cast<unsigned char> (c);
            for (const auto& o : overrides)
                if (o.code == code) return o.rows;
            if (code < kA00First || code >= kA00First + kA00Count) return blank;
            return kFontA00[code - kA00First];
        }

        /** Replace one character's glyph (used to give the S10000 stand-in font ASCII \ and ~). */
        void overrideGlyph (char c, const std::uint8_t (&rows)[8])
        {
            Override o;
            o.code = static_cast<unsigned char> (c);
            std::copy (std::begin (rows), std::end (rows), o.rows);
            overrides.push_back (o);
        }

        /**
         * Draws text with its top-left dot at (x, y), advancing advanceDots per character
         * (5 on a character LCD, 6 on the graphic LCD). With inverse, each character's whole
         * advance x 8 cell is lit and the glyph dots are cleared. Text past the right edge is
         * clipped, as on the hardware.
         */
        void text (int x, int y, const std::string& s, int advanceDots, bool inverse = false) noexcept
        {
            for (size_t i = 0; i < s.size(); ++i)
            {
                const int cx = x + static_cast<int> (i) * advanceDots;
                if (cx >= w) break;
                if (inverse) fillRect (cx, y, advanceDots, 8, true);
                const auto* rows = glyph (s[i]);
                for (int r = 0; r < 8; ++r)
                    for (int b = 0; b < 5; ++b)
                        if ((rows[r] >> (4 - b)) & 1)
                            set (cx + b, y + r, ! inverse);
            }
        }

    private:
        struct Override { int code = 0; std::uint8_t rows[8] {}; };

        int w, h;
        std::vector<std::uint8_t> dots;
        std::vector<Override> overrides;
    };
}

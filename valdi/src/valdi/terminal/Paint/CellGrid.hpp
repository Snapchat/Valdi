#pragma once

#include "valdi/terminal/Paint/Ansi.hpp"
#include "valdi/terminal/Paint/Cell.hpp"
#include "valdi/terminal/Paint/Geometry.hpp"
#include "valdi/terminal/Paint/TextLayout.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Valdi::Terminal {

/**
 * A grid of terminal cells that views paint into. Serialized once per frame with toLines(), which
 * emits the minimal SGR changes along each row. All writes are clipped to both the grid and the
 * clip rectangle that is passed in.
 */
class CellGrid {
public:
    CellGrid(int width, int height);

    int width() const;
    int height() const;
    IntRect bounds() const;

    /**
     * Writes clusters left to right starting at (x, y); zero-width clusters attach to the previous
     * cell, or to the next one when they come first. Translucent colors are blended against the
     * cell they land on.
     */
    int writeClusters(int x, int y, const std::vector<Cluster>& clusters, const Style& style, const IntRect& clip);

    /** Returns the column after the last written cluster. */
    int writeText(int x, int y, std::string_view text, const Style& style, const IntRect& clip);

    /**
     * Writes segments as one continuous run of clusters, using the clusters layout formed when a
     * segment has them so painted widths match measured ones.
     */
    int writeSegments(int x, int y, const std::vector<StyledSegment>& segments, const IntRect& clip);

    /**
     * Fills every cell of `rect` with `color`. An opaque fill replaces what was painted there, so
     * the last fill wins and text below it is covered; a translucent fill only tints the cells'
     * existing background.
     */
    void fillBackground(const IntRect& rect, const TermColor& color, const IntRect& clip);

    /** Plain text of a row span, with wide characters counted once and empty cells as spaces. */
    std::string rowText(int y, int x, int width) const;

    /** Serializes each row to a string with ANSI styling. Trailing unstyled blanks are trimmed. */
    std::vector<std::string> toLines(ColorLevel level) const;

    /** Like toLines() without any styling. */
    std::vector<std::string> toPlainLines() const;

private:
    struct Slot {
        bool occupied = false;
        Cell cell;
    };

    struct ClusterCursor {
        int x = 0;
        // Column of the last cell written, which a wide cluster leaves one short of `x - 1`.
        int lastCellX = 0;
        bool wroteCell = false;
        std::string leading;
    };

    int _width;
    int _height;
    std::vector<Slot> _slots;

    Slot& slotAt(int x, int y);
    const Slot& slotAt(int x, int y) const;
    bool inGrid(int x, int y) const;
    bool writable(const IntRect& clip, int x, int y) const;
    void clearCell(int x, int y);
    void writeCluster(ClusterCursor& cursor, int y, const Cluster& cluster, const Style& style, const IntRect& clip);
    void putCluster(int x, int y, const Cluster& cluster, const Style& style, const IntRect& clip);
};

} // namespace Valdi::Terminal

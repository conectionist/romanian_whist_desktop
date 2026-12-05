#ifndef THEME_H
#define THEME_H

#include <QBrush>
#include <QColor>
#include <QPixmap>
#include <QRectF>
#include <QSize>

#include <array>
#include <memory>
#include <string>

// The only place a colour exists. The table page is dark in both schemes, so
// `table` is one set; only tableSurface and textPrimary follow the scheme.
struct ThemeColours
{
    // The Card art window's ground (background()) and the caption written on it.
    QColor tableSurface;
    QColor textPrimary;

    // The table page's palette, copied from the mock-up's page.html. The same in
    // both schemes.
    struct TablePalette
    {
        // The room behind the table, a radial gradient from centre to edge.
        QColor roomCentre;
        QColor roomMiddle;
        QColor roomEdge;

        // What lies under the wood and felt textures, where they let it show.
        QColor woodBase;
        QColor feltBase;

        // Every panel: a vertical gradient, a gold hairline border, an inset
        // dark line and then a faint gold one inside it, and a drop shadow.
        QColor panelTop;
        QColor panelBottom;
        QColor panelBorder;
        QColor panelInnerShadow;
        QColor panelInnerLine;
        QColor panelShadow;

        // Gold for marks and borders, gold-bright for whatever is active or
        // winning; cream for text and muted for labels.
        QColor gold;
        QColor goldBright;
        QColor cream;
        QColor muted;

        // The Taken/Bid pill: on target, still owing, over. Its text always
        // carries the numbers, so the colour is never the only cue.
        QColor good;
        QColor warn;
        QColor bad;

        // Suit glyphs inside text. The black suits draw in cream, because black
        // on a dark panel would vanish - a member all the same, so no caller has
        // to know that.
        QColor redSuit;
        QColor blackSuit;

        // The green buttons: the bids, and the sheets' actions.
        QColor buttonTop;
        QColor buttonBottom;
        QColor buttonBorder;

        // The table itself. The wood's edge: a dark stroke round the rim, a faint
        // warm highlight inside it, and the darkest of the three bead rings, which
        // is the same brown as the stroke.
        QColor woodDark;
        QColor woodHighlight;

        // The bead's other two rings, from the felt outward.
        QColor beadInner;
        QColor beadMiddle;

        // The felt's vignette, light at the centre and darker toward the rim, and
        // the faint gold circle inset on it.
        QColor feltVignetteLight;
        QColor feltVignetteDark;
        QColor feltLine;

        // The shadows: the table's on the room, the rim's into the wood, and two
        // into the felt, one wide and one close to the edge.
        QColor tableShadow;
        QColor woodInnerShadow;
        QColor feltInnerShadowWide;
        QColor feltInnerShadowNear;

        // The logo plaque: its green from the centre out, the gold border and the
        // fine line inside it, the lettering's gold from top to bottom and the
        // shadow under it, and the clubs and ornaments.
        QColor logoCentre;
        QColor logoMiddle;
        QColor logoEdge;
        QColor logoBorder;
        QColor logoInnerLine;
        QColor logoTextTop;
        QColor logoTextMiddle;
        QColor logoTextBottom;
        QColor logoTextShadow;
        QColor logoOrnament;

        // The name panels. The active seat's glow, round its gold-bright ring; the
        // Taken/Bid pill's border while it is neutral, which a coloured state
        // replaces with its own.
        QColor activeGlow;
        QColor pillBorder;

        // The portrait's frame, a gold hairline. page.html also gives it a dark
        // inset line, which never shows: an inset shadow is painted under the
        // content, and the portrait's picture fills its whole content box.
        QColor portraitBorder;

        // The dark a portrait's box is filled with before its art is drawn: the
        // mock-up's vignette's outer stop, which a transparent part of a file shows.
        QColor portraitEdge;

        // The racks. The card backs' own colours are CardRenderer's; these are the
        // rack's light on them and the rail they stand in. First, the row's drop
        // shadow, under the cards and the rail together.
        QColor rackShadow;

        // Over each card in the rack: light at the far end, which rises toward
        // the viewer, and dark at the rail; and a dark hairline round its edge.
        QColor rackCardLight;
        QColor rackCardDark;
        QColor rackCardEdge;

        // The rail: its brown, lit along the edge toward the table and darker
        // along the owner's, a dark outline, and the shadow it casts.
        QColor railBase;
        QColor railLight;
        QColor railDark;
        QColor railEdge;
        QColor railShadow;

        // The played cards. Every card on the felt casts a soft shadow; the winning
        // one casts a deeper one and glows, inside a gold-bright ring.
        QColor playedShadow;
        QColor winningShadow;
        QColor winningGlow;

        // The cards in your hand. Each casts a shadow down and to the left; raised
        // under the cursor, it casts a deeper one and glows inside the winner's
        // gold-bright ring.
        QColor heldShadow;
        QColor raisedShadow;
        QColor raisedGlow;

        // The lead rhombus: gold-bright, with a dark hairline round it and a glow.
        QColor leadMarkOutline;
        QColor leadMarkGlow;

        // The bid bubble: a gold-bright pill, its words dark brown, and a soft
        // shadow under it.
        QColor bubbleText;
        QColor bubbleShadow;

        // The corner panels. A button under the cursor: its inset gold line
        // brightened, and a faint gold glow round it.
        QColor panelInnerLineHover;
        QColor buttonGlow;

        // The faint gold rules inside a panel: under the scoreboard's headings,
        // above its trump, and over the trick panel's prompt.
        QColor hudRule;

        // The trump card's shadow on the scoreboard.
        QColor trumpShadow;

        // The trump's tray, framed in the rim's wood: its shadow, its floor, the floor's
        // shadow and gold line, the gilt words cut in the floor with a dark lip above and
        // a light one below, and the sash across its corner, with its shadow.
        QColor trayShadow;
        QColor trayFloor;
        QColor trayFloorShadow;
        QColor trayLine;
        QColor trayLetters;
        QColor trayLettersLip;
        QColor trayLettersLight;
        QColor sash;
        QColor sashShadow;

        // The menu bar: a vertical gradient over a panelBorder hairline, and an
        // item's faint gold background under the cursor. Beneath the bar, on the
        // page, a faint gold glint along its edge and a soft shadow.
        QColor menuTop;
        QColor menuBottom;
        QColor menuHover;
        QColor menuGlint;
        QColor menuShadow;

        // The bid strip. Its bids are the green buttons above; each casts a small
        // shadow, or under the cursor glows inside a gold-bright ring. The one bid
        // the last bidder may not make is flat and dark, its number struck through.
        QColor bidShadow;
        QColor bidGlow;
        QColor bidDisabledFill;
        QColor bidDisabledText;
        QColor bidDisabledBorder;

        // The sheets: the scrim that dims the page under a sheet, and the faint gold
        // rules of a sheet's table, one under its headings and a fainter one under
        // each row.
        QColor scrim;
        QColor sheetHeadRule;
        QColor sheetRowRule;

        // The last trick's winner: a gold-bright ring round its card, and round that
        // this glow.
        QColor sheetWinGlow;

        bool operator==(const TablePalette&) const = default;
    };

    TablePalette table;

    // Theme's caches compare the colours they were painted from with these, so
    // every colour is a member here. Theme.cpp asserts that Theme adds none.
    bool operator==(const ThemeColours&) const = default;
};

// The colours above, and what is drawn from them.
struct Theme : ThemeColours
{
    // Qt's own type, as the caller reads QStyleHints::colorScheme(). Unknown, on a
    // platform that reports no scheme, is read as Light.
    [[nodiscard]] static Theme forScheme(Qt::ColorScheme scheme);
    [[nodiscard]] static Theme light();
    [[nodiscard]] static Theme dark();

    // The Card art window's ground, which follows the scheme. `view` is in logical
    // pixels: the pixmap is rasterized at view * dpr physical pixels and carries the
    // ratio, so it is crisp on a HiDPI display and still laid out at `view`.
    [[nodiscard]] QPixmap background(QSize view, qreal dpr) const;

    // The room behind the table: a radial gradient from `table`, dark wood fading
    // to near black, over the table page's viewport. Separate from background(),
    // which follows the colour scheme. Same size and dpr contract as background().
    [[nodiscard]] QPixmap room(QSize view, qreal dpr) const;

    // The room as a brush over `view`, in the caller's units. For TableView while a
    // resize settles: the size changes every frame, so a cached picture of the old
    // size would only be thrown away.
    [[nodiscard]] QBrush roomBrush(const QRectF& view) const;

    // The portrait with this id (avatars::catalogue()), cropped to fill `box`, over
    // portraitEdge, with the mock-up's sepia. `box`, in logical pixels, is what the caller
    // reserved, so the art never reflows the layout. An unknown id draws the bare box.
    [[nodiscard]] QPixmap avatar(const std::string& id, QSize box, qreal dpr) const;

    // The table's two textures (tools/generate_table_textures.py), as source art:
    // the wooden rim 1020x1020 with alpha, the felt 880x880. Not scaled here: the
    // table composed from them is what gets cached. Null if never embedded.
    [[nodiscard]] QPixmap woodTexture() const;
    [[nodiscard]] QPixmap feltTexture() const;

private:
    // The painters, reached only through the methods above, which hold the cache
    // lookup. They take physical pixels: every coordinate is a fraction of the box,
    // so a larger box is the same picture at more pixels.
    [[nodiscard]] QPixmap paintBackground(QSize physical) const;
    [[nodiscard]] QPixmap paintRoom(QSize physical) const;
    [[nodiscard]] QPixmap paintAvatar(const std::string& id, QSize physical) const;

    // Stamps the ratio onto what a painter returned.
    static QPixmap rasterize(QPixmap pixmap, qreal dpr);

    // Shared across copies: Theme is held by value, and a pixmap member would have
    // each copy repaint the same picture. No mutex: Theme is GUI-thread only, as
    // QPixmap is.
    struct Cache;
    std::shared_ptr<Cache> cache;
};

#endif

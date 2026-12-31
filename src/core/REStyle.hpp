#pragma once
// Platform independent, in canvas units. See RE-UI.txt for product conventions.
namespace reui {
constexpr int canvasHeight=384;
constexpr int headerHeight=34,outerMargin=4;
constexpr int pointsAt(int units,int percent){return (units*percent+100)/200;}
constexpr int zoomValues[]={100,125,150,175,200,250,300};
constexpr int textSize=19,titleSize=20;
constexpr double regularSpacing=-.19,strongSpacing=-.12;
using Color=unsigned;
struct Palette {
    Color outside,body,title,text,edge,field,divider,screen,caption,ink,
          accent,aqua,cyan,orange,off,outline;
};
// Both presets share the VOCO Tool palette.
constexpr Palette dark{
    0x363636,0x4f4f4f,0x686868,0xdfdfdf,0x191919,0x3d3d3d,0x303030,0x202020,
    0xb5b5b5,0x242424,0xff9b3e,0x1dc7d6,0x5bc0d4,0xf5a64a,0xa5a5a5,0x313131};
constexpr Palette light{
    0xd9d9d9,0xa6a6a6,0xbcbcbc,0x191919,0x494949,0xcdcdcd,0x676767,0x242424,
    0xa6a6a6,0x242424,0xffbf00,0x06ecff,0x06ecff,0xffbf00,0xa0a0a0,0x505050};
enum class Theme : int {Dark,Light};
constexpr const Palette& colors(Theme theme){return theme==Theme::Light?light:dark;}
}

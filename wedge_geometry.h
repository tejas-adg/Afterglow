#pragma once
#include <cmath>  // Ellipse radii and surface normals.
#include <d2d1.h>  // Direct2D paths and quadratic and cubic segments.
#include <wrl/client.h>  // Ownership of geometry and sink interfaces.

namespace glow {
using Microsoft::WRL::ComPtr;
// The solid pink stroke is centered on the ellipse. Its halo is translucent.
constexpr float rimStroke = 1.8f;

// In wedge coordinates (+x outward, +y clockwise), find a point on the
// outer stroke by offsetting the ellipse along its unit surface normal.
// axis is the band's heading relative to the ellipse's major axis.
inline D2D1_POINT_2F rimEdge(float rx,float ry,float axis,float offset) {
    const float u=std::cos(axis+offset), v=std::sin(axis+offset);
    const float distance=1/std::hypot(u/rx,v/ry);
    const float nx=u/(rx*rx), ny=v/(ry*ry);
    const float normalScale=(rimStroke/2)/std::hypot(nx,ny);
    const float ex=distance*u+normalScale*nx, ey=distance*v+normalScale*ny;
    return {ex*std::cos(axis)+ey*std::sin(axis),ey*std::cos(axis)-ex*std::sin(axis)};
}

// Local coordinates are in DIPs so Direct2D flattens the curves at display scale.
// Build one closed Direct2D fill path using positive side length and base half-width in DIPs.
// Level is this band's smoothed value in [0,1]. The shoulder spans 48% of the base width.
// Its crown rises by width * level * (0.45 + 0.40 * level). Projecting the first handle along the side
// and mirroring the final handles gives tangent continuity at both shoulders and the crest. Zero is flat.
// Return an owning geometry pointer, or an empty pointer if creating or closing the path fails.
inline ComPtr<ID2D1PathGeometry> wedgeOutline(ID2D1Factory* factory, float length, float level,
                                      D2D1_POINT_2F left,D2D1_POINT_2F middle,D2D1_POINT_2F right) {
    ComPtr<ID2D1PathGeometry> path;
    ComPtr<ID2D1GeometrySink> sink;
    if(FAILED(factory->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) return {};
    const float width=(right.y-left.y)/2;
    const float shoulder=0.48f*width;
    const float rise=width*level*(0.45f+0.40f*level);
    const float crest=middle.x+length+rise;
    const float lead=0.52f*rise;
    const float end=middle.x+length;
    const float leftInset=lead*(-shoulder-left.y)/(end-left.x);
    const float rightInset=lead*(right.y-shoulder)/(end-right.x);
    const float handle=shoulder*(0.64f-0.14f*level);
    sink->BeginFigure(left,D2D1_FIGURE_BEGIN_FILLED);
    sink->AddLine({end,-shoulder});
    if(level>0) {
        // The first handle follows the side. Mirrored crest handles share a tangent.
        sink->AddBezier({{end+lead,-shoulder+leftInset},{crest,-handle},{crest,0}});
        sink->AddBezier({{crest,handle},{end+lead,shoulder-rightInset},{end,shoulder}});
    } else {
        sink->AddLine({end,shoulder});
    }
    sink->AddLine(right);
    // A quadratic interpolates both feet and the middle of this six-degree arc.
    // The shared endpoints keep the cap, sides and curved foot in one fill.
    sink->AddQuadraticBezier({{2*middle.x-(left.x+right.x)/2,
                               2*middle.y-(left.y+right.y)/2},left});
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    if(FAILED(sink->Close())) return {};
    return path;
}
}

#pragma once
#include "v2/raster.h"
#include <cmath>
// Deterministic coloured landscape for exercise and regression tests.
// It uses no external photos, personal data, fonts or graphics files.
namespace specimen {
struct RGB {
    double r, g, b;
    RGB shade(double v) const { return {r+v,g+v,b+v}; }
};
inline RGB mix(RGB a, RGB b, double t) {
    t=std::clamp(t,0.,1.);
    return {a.r+(b.r-a.r)*t,a.g+(b.g-a.g)*t,a.b+(b.b-a.b)*t};
}
inline double noise(int i, int j) {
    auto n = std::uint32_t(i) * 3739139u + std::uint32_t(j) * 12933131u;
    n = (n ^ (n >> 13)) * 0x459bc2dbu;
    n ^= n >> 16;
    return double(n & 65535)/65535. - .5;
}
inline double wave(double x, int k) {
    int i = int(std::floor(x));
    auto t = x-i;
    t=t*t*(3-2*t);
    return noise(i,k)*(1-t)+noise(i+1,k)*t;
}
inline double ridge(double x, int k) {
    double out=0;
    for (int j=0;j<7;++j) out+=wave(x*(1<<j)*7,k+17*j)/std::pow(1.83,j);
    return out;
}
inline inator::Raster landscape(unsigned w = 1280,unsigned h = 800) {
    using namespace inator;
    Raster img(w,h);
    for (unsigned i=0;i<w;++i) {
        auto x=double(i)/w;
        auto back=.43+.14*ridge(x,11)+.12*std::sin(x*5.7-2.1);
        auto middle=.54+.12*ridge(x,33)+.07*std::sin(x*5.-.65);
        auto front=.66+.10*ridge(x,96)-.15*std::pow(std::abs(x-.5)*2.,1.4);
        auto shore=.96-.34*std::pow(std::abs(x-.46)*2.,1.8)+.065*ridge(x,63);
        for (unsigned j=0;j<h;++j) {
            auto y=double(j)/h;
            auto dx=(x-.67)*w/h, dy=y-.302;
            double radius=std::sqrt(dx*dx+dy*dy);
            auto color=mix({35,75,124},{240,165,127},std::pow(y/.52,.82));
            color=mix(color,{255,215,152},.7*std::exp(-6.*radius));
            color=mix(color,{255,239,184},(.094-radius)*h+1.);
            const double surface=.681;
            auto yy=y>surface ? surface-(y-surface)*.72+.004*noise(i/28,j) : y;
            if (yy>back) color=mix({94,106,140},{212,152,145},(yy-back)*4.7);
            if (yy>middle) color=mix({62,102,127},{139,139,152},(yy-middle)*4.);
            if (yy>front) color=mix({26,70,90},{73,104,119},(yy-front)*3.);
            if (y>surface) {
                double ripples=4*noise(i/21,j)+10*noise(i/91,j/2);
                color=mix(color,{52,121,145},(y-surface)*2.6+.15).shade(ripples);
                color=mix(color,{255,192,132},std::exp(-18.*std::abs(dx+.12*noise(i/24,j)))*(.8-(y-surface))*(.85+.7*noise(i/16,j)));
            }
            if (y>shore) color=mix({13,43,59},{21,54,68},(y-shore)*4.);
            color=color.shade(3.8*noise(i,j));
            auto p=&img.rgba[4*(j*w+i)];
            p[0]=Byte(std::clamp(color.r,0.,255.));
            p[1]=Byte(std::clamp(color.g,0.,255.));
            p[2]=Byte(std::clamp(color.b,0.,255.));
        }
    }
    return img;
}
} // namespace specimen

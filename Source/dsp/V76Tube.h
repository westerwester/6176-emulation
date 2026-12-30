// V76 Vintage Channel Strip - physically informed triode gain stage
//
// Model summary
//  * Plate current: Koren triode equation (12AX7A published fit, 6072A fitted
//    to datasheet points: mu 44, ex 1.108, kg1 1346, kp 206.8).
//  * Load line solved offline into a table Vp(Vgk_open) (cubic Hermite lookup).
//  * Grid conduction: Child-law grid current (k * (Vgk - Von)^1.5) loading the
//    source impedance -> soft but asymmetric clamping of positive grid swing.
//  * Dynamic bias: cathode bypass capacitor integrates plate current (bias
//    drifts with programme asymmetry); for capacitor-coupled grids the grid
//    current charges the coupling capacitor ("blocking" distortion).
//  * Negative feedback is solved without unit delay (zero-delay feedback,
//    Newton-Raphson on the scalar loop equation), so changing the feedback
//    amount changes gain, distortion and bandwidth together, as in the 610.
#pragma once

#include "V76Utils.h"

namespace v76
{
struct TriodeModel
{
    double mu, ex, kg1, kp, kvb;

    static TriodeModel ecc83() noexcept { return { 100.0, 1.4, 1060.0, 600.0, 300.0 }; }   // 12AX7A
    static TriodeModel t6072() noexcept { return { 44.0, 1.108, 1346.0, 206.8, 300.0 }; }  // 6072A / 12AY7

    double plateCurrent (double vpk, double vgk) const noexcept
    {
        if (vpk <= 0.0) return 0.0;
        const double arg = kp * (1.0 / mu + vgk / std::sqrt (kvb + vpk * vpk));
        const double soft = arg > 40.0 ? arg : std::log1p (std::exp (arg));
        const double e1 = vpk / kp * soft;
        return e1 > 0.0 ? 2.0 * std::pow (e1, ex) / kg1 : 0.0;
    }
};

struct TriodeCircuit
{
    double bPlus = 250.0;        // supply (V)
    double rPlate = 100.0e3;     // plate load (ohm)
    double rCathode = 1.5e3;     // cathode resistor (ohm)
    double cCathode = 22.0e-6;   // cathode bypass capacitor (F)
    double rGridSource = 10.0e3; // impedance seen by the grid (ohm)
    double gridK = 1.0e-3;       // grid current coefficient (A / V^1.5)
    double gridOn = -0.25;       // grid conduction onset relative to cathode (V)
};

//==============================================================================
class TubeTable
{
public:
    void build (const TriodeModel& m, const TriodeCircuit& c, double vMin = -80.0, double vMax = 80.0, int n = 4096)
    {
        model = m; circ = c;
        lo = vMin; hi = vMax; num = n;
        step = (hi - lo) / (double) (num - 1);
        invStep = 1.0 / step;

        // quiescent point with cathode bias: Ip0 = f(Vpk = B - Ip0 (Rp + Rk), Vgk = -Ip0 Rk)
        double a = 1.0e-9, b = c.bPlus / (c.rPlate + c.rCathode);
        for (int i = 0; i < 100; ++i)
        {
            const double iq = 0.5 * (a + b);
            const double f = m.plateCurrent (c.bPlus - iq * (c.rPlate + c.rCathode), -iq * c.rCathode) - iq;
            (f > 0.0 ? a : b) = iq;
        }
        ip0 = 0.5 * (a + b);
        vk0 = ip0 * c.rCathode;
        supply = c.bPlus - vk0; // plate-to-cathode supply with bypassed cathode
        invRp = 1.0 / c.rPlate;

        nodes.assign ((size_t) num, Node {});
        double guess = supply * 0.5;
        for (int i = 0; i < num; ++i)
        {
            const double vo = lo + step * i;
            double g = 0.0, dclamp = 1.0;
            const double vgk = gridClamp (vo, g, dclamp);
            double dPlate = 0.0;
            const double v = solvePlate (vgk, guess, dPlate);
            guess = v;
            auto& nd = nodes[(size_t) i];
            nd.vp = v;
            nd.m = dPlate * dclamp * step; // Hermite tangent (per table step)
            nd.ip = (supply - v) / c.rPlate;
            nd.ig = g;
        }
        double tmpG = 0.0, tmpD = 1.0, dP = 0.0;
        vp0 = solvePlate (gridClamp (-vk0, tmpG, tmpD), supply * 0.6, dP);
        gain0 = -dP;
    }

    // Cubic Hermite lookup of plate voltage vs open-circuit grid-cathode voltage.
    inline void lookup (double vo, double& outVp, double& outDvp) const noexcept
    {
        const double x = (vo - lo) * invStep;
        if (x <= 0.0)
        {
            outDvp = nodes.front().m * invStep;
            outVp = nodes.front().vp + outDvp * (vo - lo);
            return;
        }
        if (x >= (double) (num - 1))
        {
            outDvp = nodes.back().m * invStep;
            outVp = nodes.back().vp + outDvp * (vo - hi);
            return;
        }
        const int i = (int) x;
        const double t = x - (double) i;
        const Node& n0 = nodes[(size_t) i];
        const Node& n1 = nodes[(size_t) i + 1];
        const double d = n1.vp - n0.vp;
        // Hermite in the form p0 + t*(m0 + t*(3d - 2m0 - m1 + t*(m0 + m1 - 2d)))
        const double c2 = 3.0 * d - 2.0 * n0.m - n1.m;
        const double c3 = n0.m + n1.m - 2.0 * d;
        outVp = n0.vp + t * (n0.m + t * (c2 + t * c3));
        outDvp = (n0.m + t * (2.0 * c2 + 3.0 * t * c3)) * invStep;
    }

    inline double gridCurrent (double vo) const noexcept
    {
        if (vo <= circ.gridOn) return 0.0;
        const double x = clampv ((vo - lo) * invStep, 0.0, (double) (num - 1) - 1.0e-9);
        const int i = (int) x;
        const double t = x - (double) i;
        return nodes[(size_t) i].ig + t * (nodes[(size_t) i + 1].ig - nodes[(size_t) i].ig);
    }

    double plateCurrentFromVp (double v) const noexcept { return (supply - v) * invRp; }

    double getVp0() const noexcept { return vp0; }
    double getIp0() const noexcept { return ip0; }
    double getVk0() const noexcept { return vk0; }
    double getOpenLoopGain() const noexcept { return gain0; } // |dVp/dVg| at the quiescent point
    const TriodeCircuit& getCircuit() const noexcept { return circ; }

private:
    double gridClamp (double vo, double& igOut, double& dvdvo) const noexcept
    {
        igOut = 0.0;
        dvdvo = 1.0;
        if (vo <= circ.gridOn) return vo;
        // v + Rs * k * (v - Von)^1.5 = vo
        const double rk = circ.rGridSource * circ.gridK;
        double v = circ.gridOn + std::min (vo - circ.gridOn, 1.0);
        for (int i = 0; i < 60; ++i)
        {
            const double d = std::max (0.0, v - circ.gridOn);
            const double f = v + rk * d * std::sqrt (d) - vo;
            const double fp = 1.0 + 1.5 * rk * std::sqrt (d);
            const double nv = std::max (circ.gridOn, v - f / fp);
            const bool done = std::abs (nv - v) < 1.0e-13;
            v = nv;
            if (done) break;
        }
        const double d = std::max (0.0, v - circ.gridOn);
        igOut = circ.gridK * d * std::sqrt (d);
        dvdvo = 1.0 / (1.0 + 1.5 * rk * std::sqrt (d));
        return v;
    }

    // Plate-to-cathode voltage on the load line for a given Vgk (safeguarded
    // Newton), plus dVp/dVgk from the implicit function theorem.
    double solvePlate (double vgk, double guess, double& dVpdVgk) const noexcept
    {
        const double S = supply, rp = circ.rPlate;
        auto f = [&] (double v) { return model.plateCurrent (v, vgk) - (S - v) / rp; };
        double a = 0.0, b = S;
        double v = clampv (guess, 1.0e-6, S - 1.0e-6);
        for (int i = 0; i < 60; ++i)
        {
            const double fv = f (v);
            if (fv > 0.0) b = v; else a = v;
            const double h = 1.0e-4;
            const double dIp = (model.plateCurrent (v + h, vgk) - model.plateCurrent (v - h, vgk)) / (2.0 * h);
            const double fp = dIp + 1.0 / rp;
            double nv = v - fv / fp;
            if (! (nv > a && nv < b)) nv = 0.5 * (a + b);
            const bool done = std::abs (nv - v) < 1.0e-11;
            v = nv;
            if (done) break;
        }
        const double h = 1.0e-5;
        const double dIdv = (model.plateCurrent (v + h, vgk) - model.plateCurrent (v - h, vgk)) / (2.0 * h);
        const double dIdg = (model.plateCurrent (v, vgk + h) - model.plateCurrent (v, vgk - h)) / (2.0 * h);
        dVpdVgk = -dIdg / (dIdv + 1.0 / rp);
        return v;
    }

    TriodeModel model {};
    TriodeCircuit circ {};
    struct Node { double vp = 0, m = 0, ip = 0, ig = 0; };
    std::vector<Node> nodes;
    double lo = -80, hi = 80, step = 1, invStep = 1;
    int num = 2;
    double ip0 = 0, vk0 = 0, vp0 = 0, gain0 = 1, supply = 250, invRp = 1.0e-5;
};

//==============================================================================
class TubeStage
{
public:
    void init (const TubeTable* t, double sampleRate, bool capacitorCoupledGrid,
               double couplingCap = 0.1e-6, double gridLeak = 470.0e3)
    {
        table = t;
        capCoupled = capacitorCoupledGrid;
        cc = couplingCap;
        rLeak = gridLeak;
        setSampleRate (sampleRate);
        reset();
    }
    void setSampleRate (double fs) noexcept
    {
        dt = 1.0 / fs;
        if (table != nullptr)
        {
            const auto& c = table->getCircuit();
            kC = dt / c.cCathode;
            kCnorm = 1.0 / (1.0 + kC / c.rCathode);
        }
        kB = dt / cc;
        kBnorm = 1.0 / (1.0 + kB / rLeak);
    }
    void reset() noexcept
    {
        vk = table ? table->getVk0() : 0.0;
        vBlock = 0.0;
        y = yPrev = 0.0;
    }

    // Solves y = F(x - fbA * y - fbB). y is the AC plate swing, sign-normalised
    // (positive for positive grid drive). x and y are in volts.
    inline double process (double x, double fbA, double fbB) noexcept
    {
        const double vp0 = table->getVp0();
        const double offset = -vBlock - vk;
        double yy = 2.0 * y - yPrev; // linear extrapolation: excellent guess at oversampled rates
        double vpv = 0.0, dv = 0.0, vo = 0.0;
        for (int it = 0; it < 8; ++it)
        {
            vo = x - fbA * yy - fbB + offset;
            table->lookup (vo, vpv, dv);
            const double G = yy - (vp0 - vpv);
            const double step = G / (1.0 - fbA * dv);
            yy -= step;
            // quadratic convergence: after a step this small the residual is < 1e-12 V
            if (std::abs (step) < 2.0e-6) break;
        }
        // state updates (cathode bypass capacitor, grid coupling capacitor);
        // vpv / vo belong to the last Newton iterate (difference < 1e-8 V)
        vk = (vk + kC * table->plateCurrentFromVp (vpv)) * kCnorm;
        if (capCoupled)
            vBlock = (vBlock + kB * table->gridCurrent (vo)) * kBnorm;
        yPrev = y;
        y = yy;
        return yy;
    }

    double getBiasShift() const noexcept { return (vk - (table ? table->getVk0() : 0.0)) + vBlock; }

private:
    const TubeTable* table = nullptr;
    bool capCoupled = false;
    double cc = 0.1e-6, rLeak = 470.0e3, dt = 1.0 / 48000.0;
    double vk = 0.0, vBlock = 0.0, y = 0.0, yPrev = 0.0;
    double kC = 0.0, kCnorm = 1.0, kB = 0.0, kBnorm = 1.0;
};

} // namespace v76

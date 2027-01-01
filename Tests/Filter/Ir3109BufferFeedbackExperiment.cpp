// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later.
#if defined(SWARAXT_IR3109_BUFFER_AUDITION)
#define SWARAXT_IR3109_SOLVER_TRACE 1
#endif
#include "Ir3109SolverReference.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>

namespace {
using Access = swaraxt::Ir3109SolverAccess;
using Board = swaraxt::Ir3109BoardCore;
using Pole = swaraxt::Ir3109Pole;
constexpr double nativeRate = 20000000.0 / 510.0;
constexpr double rail = 5.0;

enum class FeedbackTap { capacitor, buffer };

struct Stage {
    Pole::State state;
    double midpoint;
    double residual;
};

Stage solveStage(const Pole& pole, Pole::State old, double input, FeedbackTap tap) noexcept {
    const double g = pole.tptGain();
    const double volts = 2.0 * swaraxt::kOtaThermalVoltageVolts;
    const double attenuation = pole.traits().differentialInputAttenuation;
    const auto midpoint = [&](double current) { return old.integrator + g * current; };
    const auto residual = [&](double current) {
        const double y = midpoint(current);
        const double feedback = tap == FeedbackTap::buffer ? std::clamp(y, -rail, rail) : y;
        const double response = swaraxt::ir3109OtaTanh((input - feedback) * attenuation / volts)
            * volts / attenuation;
        return current - std::clamp(response, -8.0, 8.0);
    };

    // The local feedback is nondecreasing in current, so the residual is
    // strictly increasing. This bracket is the maximum normalized OTA current.
    const double limit = std::min(8.0, volts / attenuation);
    double lo = -limit, hi = limit;
    double current = 0.0, error = residual(current);
    for (int i = 0; i < 48 && std::abs(error) > 1.e-13; ++i) {
        if (error < 0.0) lo = current;
        else hi = current;
        current = (lo + hi) * 0.5;
        error = residual(current);
    }
    const double y = midpoint(current);
    return {{std::clamp(y + g * current, -8.0, 8.0), std::clamp(y, -rail, rail)}, y, error};
}

using Stages = std::array<Stage, 4>;
struct Experiment {
    Board board;
    Stages stages{};
    double loopResidual = 0.0;

    float process(float input, FeedbackTap tap, int iterations, bool converged) {
        const auto equation = Access::prepare(board, input);
        const auto& poles = Access::poles(equation.board);
        const auto evaluate = [&](double feedback) {
            double drive = .68 * equation.mixer + equation.feedback(feedback);
            Stages next{};
            for (std::size_t i = 0; i < poles.size(); ++i) {
                next[i] = solveStage(poles[i], stages[i].state, drive, tap);
                drive = next[i].state.output;
            }
            return next;
        };

        // Preserve the shipping budget in the normal comparison. The offline
        // reference instead solves the monotone outer feedback equation.
        double estimate = stages.back().state.output;
        double lo = -rail, hi = rail;
        const int steps = converged ? 48 : iterations;
        for (int i = 0; i < steps && equation.bias > 0.0; ++i) {
            const double error = evaluate(estimate).back().state.output - estimate;
            if (std::abs(error) < (converged ? 1.e-11 : 1.e-9)) break;
            if (converged) {
                if (error > 0.0) lo = estimate;
                else hi = estimate;
                estimate = (lo + hi) * 0.5;
            } else {
                estimate += .72 * error;
            }
        }

        stages = evaluate(estimate);
        loopResidual = equation.bias > 0.0 ? stages.back().state.output - estimate : 0.0;
        board = equation.board;
        return Access::commitOutput(board, stages.back().state.output);
    }
};

struct Summary {
    double peak = 0.0, squares = 0.0, releasePeak = 0.0, endSquares = 0.0;
    double firstCrossing = -1.0, lastCrossing = -1.0, previous = 0.0;
    int sample = 0, periods = 0, endSamples = 0;
    std::array<int, 4> rails{};
    void add(double y, double rate, bool releasing, bool end) {
        peak = std::max(peak, std::abs(y));
        squares += y * y;
        if (releasing) releasePeak = std::max(releasePeak, std::abs(y));
        if (end) {
            endSquares += y * y;
            ++endSamples;
            if (previous < 0.0 && y >= 0.0) {
                const double crossing = (sample - 1 - previous / (y - previous)) / rate;
                if (firstCrossing < 0.0) firstCrossing = crossing;
                else { lastCrossing = crossing; ++periods; }
            }
        }
        ++sample;
        previous = y;
    }
    void write(std::ostream& out) const {
        out << ',' << peak << ',' << std::sqrt(squares / sample) << ',' << releasePeak
            << ',' << std::sqrt(endSquares / endSamples) << ','
            << (periods != 0 ? periods / (lastCrossing - firstCrossing) : 0.0);
        for (int count : rails) out << ',' << count;
    }
};

struct Mode { const char* name; int factor, iterations; bool converged = false; };
struct Scene { const char* name; double cv, resonance; float drive; bool impulse = false; };

bool run(const Mode& mode, const Scene& scene, std::ostream& trace) {
    const double rate = nativeRate * mode.factor;
    Board shipping;
    Experiment capacitor, buffer;
    for (auto* board : {&shipping, &capacitor.board, &buffer.board}) {
        board->prepare(rate);
        board->setTargets(1000.0, scene.resonance, 1.0, scene.cv);
        board->reset();
    }
    Summary a, c, b;
    double maxDifference = 0.0, firstDifferenceTime = -1.0;
    double maxStageResidual = 0.0, maxLoopResidual = 0.0;
    bool valid = true;
    const int count = static_cast<int>(rate * .12);
    for (int i = 0; i < count; ++i) {
        const double time = i / rate;
        const bool releasing = !scene.impulse && time >= .05;
        const float input = scene.impulse ? (i < mode.factor ? scene.drive : 0.0f)
            : releasing ? 0.0f : scene.drive * static_cast<float>(std::sin(2 * swaraxt::kPi * 440.0 * time));
        if (releasing)
            for (auto* board : {&shipping, &capacitor.board, &buffer.board})
                board->setTargets(1000.0, scene.resonance, 0.0, scene.cv);

        const float baseline = shipping.process(input, mode.iterations);
        const float cap = capacitor.process(input, FeedbackTap::capacitor, mode.iterations, mode.converged);
        const float pin = buffer.process(input, FeedbackTap::buffer, mode.iterations, mode.converged);
        const auto shippingState = Access::state(shipping);
        for (std::size_t p = 0; p < capacitor.stages.size(); ++p) {
            a.rails[p] += std::abs(shippingState[2 * p + 1]) == rail;
            c.rails[p] += std::abs(capacitor.stages[p].state.output) == rail;
            b.rails[p] += std::abs(buffer.stages[p].state.output) == rail;
            for (const auto* stage : {&capacitor.stages[p], &buffer.stages[p]}) {
                valid &= std::isfinite(stage->midpoint) && std::isfinite(stage->residual);
                maxStageResidual = std::max(maxStageResidual, std::abs(stage->residual));
            }
        }
        maxLoopResidual = std::max({maxLoopResidual, std::abs(capacitor.loopResidual), std::abs(buffer.loopResidual)});
        valid &= std::isfinite(baseline) && std::isfinite(cap) && std::isfinite(pin);
        a.add(baseline, rate, releasing, time >= .09);
        c.add(cap, rate, releasing, time >= .09);
        b.add(pin, rate, releasing, time >= .09);
        maxDifference = std::max(maxDifference, std::abs(static_cast<double>(pin) - cap));
        if (firstDifferenceTime < 0.0 && pin != cap)
            firstDifferenceTime = time;
        if (scene.drive == 1.0f && scene.cv == 5.0 && !scene.impulse && mode.factor == 2) {
            trace << time << ',' << input << ',' << baseline << ',' << cap << ',' << pin
                << ',' << shippingState[0] << ',' << shippingState[1];
            for (const auto* stage : {&capacitor.stages.front(), &buffer.stages.front()})
                trace << ',' << stage->midpoint << ',' << stage->state.integrator << ',' << stage->state.output;
            trace << ',' << capacitor.loopResidual << ',' << buffer.loopResidual << '\n';
        }
    }

    std::cout << scene.name << ',' << mode.name << ',' << count;
    a.write(std::cout);
    c.write(std::cout);
    b.write(std::cout);
    std::cout << ',' << maxDifference << ',' << firstDifferenceTime << ','
        << maxStageResidual << ',' << maxLoopResidual << '\n';
    return valid && maxStageResidual < 1.e-10 && (!mode.converged || maxLoopResidual < 1.e-9)
        && (scene.drive != .001f || maxDifference == 0.0);
}

bool checkStage() {
    swaraxt::Ir3109StageTraits traits;
    traits.differentialInputAttenuation = 0.0081229112513925;
    Pole pole(traits);
    pole.setSampleRate(80000.0);
    pole.setCutoffHz(18000.0);
    const auto quietCap = solveStage(pole, {}, .1, FeedbackTap::capacitor);
    const auto quietPin = solveStage(pole, {}, .1, FeedbackTap::buffer);
    if (quietCap.state.integrator != quietPin.state.integrator || quietCap.state.output != quietPin.state.output)
        return false;
    for (const double sign : {-1.0, 1.0}) {
        const Pole::State initial{sign * 6.0, sign * rail};
        const auto cap = solveStage(pole, initial, sign * 6.0, FeedbackTap::capacitor);
        const auto pin = solveStage(pole, initial, sign * 6.0, FeedbackTap::buffer);
        const auto unwind = solveStage(pole, initial, sign * 3.0, FeedbackTap::buffer);
        // At the rail the OTA sees exactly one volt of differential drive.
        const double knee = 2.0 * swaraxt::kOtaThermalVoltageVolts / traits.differentialInputAttenuation;
        const double expected = std::min(8.0, 6.0 + 2.0 * pole.tptGain() * knee * std::tanh(1.0 / knee));
        if (cap.state.integrator != initial.integrator || std::abs(sign * pin.state.integrator - expected) > 1.e-10
            || pin.state.output != sign * rail || sign * unwind.state.integrator >= 6.0
            || std::abs(pin.residual) > 1.e-10 || std::abs(unwind.residual) > 1.e-10)
            return false;
    }
    return true;
}
#if defined(SWARAXT_IR3109_BUFFER_AUDITION)
bool verifyAudition() {
    int samples = 0, railSamples = 0;
    double maxStateError = 0.0, maxOutputError = 0.0;
    for (const auto& mode : {Mode{"Eco", 2, 4}, Mode{"Normal", 4, 4}, Mode{"High", 4, 8}}) {
        Board board;
        const double rate = mode.factor * nativeRate;
        board.prepare(rate);
        board.setTargets(1000.0, 1.0, 1.0, 5.0);
        board.reset();
        for (int i = 0; i < 2048 * mode.factor; ++i) {
            const double time = i / rate;
            const double level = i < 512 * mode.factor ? .001 : 1.5;
            const float input = static_cast<float>(level * std::sin(2.0 * swaraxt::kPi * 440.0 * time));
            Experiment reference;
            reference.board = board;
            const auto& poles = Access::poles(board);
            for (std::size_t p = 0; p < poles.size(); ++p)
                reference.stages[p].state = poles[p].snapshot();

            const auto prior = reference.stages;
            const auto equation = Access::prepare(board, input);
            const double expected = reference.process(input, FeedbackTap::buffer, mode.iterations, false);
            const double actual = board.process(input, mode.iterations);
            if (! std::isfinite(expected) || ! std::isfinite(actual))
                return false;
            maxOutputError = std::max(maxOutputError, std::abs(actual - expected));

            // Check the whole output with independent outer iterations above.
            // Compare the poles at the same final outer estimate to isolate
            // the local solve from decisions at the outer stopping threshold.
            const auto& trace = board.solverTraceForTests();
            double drive = .68 * trace.mixer + equation.feedback(trace.estimate);
            for (std::size_t p = 0; p < poles.size(); ++p) {
                const auto wanted = solveStage(poles[p], prior[p].state, drive, FeedbackTap::buffer).state;
                drive = wanted.output;
                const auto got = poles[p].snapshot();
                if (! std::isfinite(got.integrator) || ! std::isfinite(got.output))
                    return false;
                maxStateError = std::max({maxStateError, std::abs(got.integrator - wanted.integrator),
                                         std::abs(got.output - wanted.output)});
                railSamples += std::abs(wanted.output) == rail;
            }
            ++samples;
        }
    }
    std::cout << "Audition path: " << samples << " samples, " << railSamples << " stage rail hits, "
        << "max state error " << maxStateError << " V, max output error " << maxOutputError << '\n';
    return railSamples > 0 && maxStateError < 1.e-10 && maxOutputError < 1.e-7;
}
#endif
}

int main(int argc, char** argv) {
#if defined(SWARAXT_IR3109_BUFFER_AUDITION)
    if (argc == 2 && std::string(argv[1]) == "--verify-audition")
        return verifyAudition() ? 0 : 1;
#endif
    std::ofstream trace(argc > 1 ? argv[1] : "buffer-feedback-eco-trace.csv");
    if (!trace || !checkStage()) {
        std::cerr << "Failed to open the trace or the stage qualification failed\n";
        return 1;
    }
    trace << std::setprecision(17)
        << "time_s,input,shipping_output,cap_output,buffer_output,shipping_s1_state,shipping_s1_pin,"
           "cap_s1_midpoint,cap_s1_state,cap_s1_pin,buffer_s1_midpoint,buffer_s1_state,buffer_s1_pin,"
           "cap_outer_residual,buffer_outer_residual\n";
    std::cout << std::setprecision(17) << "scene,mode,samples";
    for (const char* path : {"shipping", "capacitor", "buffer"})
        for (const char* metric : {"peak", "rms", "release_peak", "end_rms", "end_frequency_hz",
                                   "rail_1", "rail_2", "rail_3", "rail_4"})
            std::cout << ',' << path << '_' << metric;
    std::cout << ",max_experimental_output_delta,first_experimental_divergence_s,max_local_residual_v,max_outer_residual_v\n";
    bool ok = true;
    for (const auto& mode : {Mode{"Eco", 2, 4}, Mode{"Normal", 4, 4}, Mode{"High", 4, 8},
                            Mode{"16x", 16, 8}, Mode{"4x-converged", 4, 8, true}}) {
        for (const auto& scene : {Scene{"low-level", 4.5, .5, .001f}, Scene{"driven", 4.0, .82, 1.0f},
                                 Scene{"full-resonance", 5.0, 1.0, 1.0f}, Scene{"overdrive", 5.0, 1.0, 4.0f},
                                 Scene{"self-oscillation", 4.5, 1.0, 1.0f, true},
                                 Scene{"self-oscillation-top", 5.0, 1.0, 1.0f, true}})
            ok &= run(mode, scene, trace);
    }
    trace.close();
    if (!ok) std::cerr << "A numerical check failed\n";
    return ok && trace && std::cout ? 0 : 1;
}

/*
 This file is part of Banksia, a chess and xiangqi tournament manager.

 Copyright (c) 2019-2026 Nguyen Hong Pham (github@nguyenpham)

 Banksia is free software: you can redistribute it and/or modify it under the
 terms of the GNU General Public License as published by the Free Software
 Foundation, either version 3 of the License, or (at your option) any later
 version.

 Banksia is distributed in the hope that it will be useful, but WITHOUT ANY
 WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR
 A PARTICULAR PURPOSE. See the GNU General Public License for more details.

 You should have received a copy of the GNU General Public License along with
 this program. If not, see <https://www.gnu.org/licenses/>.
 */

#include "elosolver.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace banksia {

    namespace {

        constexpr double kLn10Over400 = 2.302585092994046 / 400.0;

        inline double eloToGamma(double elo)
        {
            return std::exp(elo * kLn10Over400);
        }

        inline double gammaToElo(double gamma)
        {
            return std::log(gamma) / kLn10Over400;
        }

        /// A game's three outcome probabilities for i as White against j.
        struct Outcome
        {
            double win, loss, draw;
        };

        inline Outcome outcomeProbabilities(double gi, double gj, double a, double d)
        {
            const double dw = gi * a + gj * d; /// denominator of the win term
            const double dl = gj + gi * a * d; /// denominator of the loss term
            Outcome o;
            o.win = gi * a / dw;
            o.loss = gj / dl;
            o.draw = 1.0 - o.win - o.loss;
            return o;
        }

        /// Guard a probability before taking its logarithm. A draw probability can
        /// legitimately reach zero when the draw parameter collapses to 1, and one
        /// -inf would poison the whole comparison.
        inline double safeLog(double p)
        {
            return std::log(std::max(p, 1e-300));
        }

    } // namespace

    namespace {

        /// Log-likelihood from strengths directly.
        ///
        /// The line search over the draw parameter calls this repeatedly, and taking
        /// exp() of two ratings per pair per call was most of the solver's run time:
        /// a sweep costs O(pairs), and fitting two scalars by 40-point golden section
        /// each was costing eighty times that.
        double logLikelihoodGamma(const std::vector<double>& gamma, const std::vector<EloPair>& pairs,
                                  double a, double d)
        {
            double total = 0.0;
            for (const auto& p : pairs) {
                const double gi = gamma[p.i];
                const double gj = gamma[p.j];

                const Outcome ij = outcomeProbabilities(gi, gj, a, d);
                total += p.wij * safeLog(ij.win) + p.lij * safeLog(ij.loss)
                         + (p.dij + p.priorDrawIJ) * safeLog(ij.draw);

                /// Colours reversed: j is White now, so j carries the advantage.
                const Outcome ji = outcomeProbabilities(gj, gi, a, d);
                total += p.wji * safeLog(ji.win) + p.lji * safeLog(ji.loss)
                         + (p.dji + p.priorDrawJI) * safeLog(ji.draw);
            }
            return total;
        }

    } // namespace

    double eloLogLikelihood(const std::vector<double>& elo, const std::vector<EloPair>& pairs,
                            double advantage, double drawElo)
    {
        std::vector<double> gamma(elo.size());
        for (std::size_t k = 0; k < elo.size(); ++k)
            gamma[k] = eloToGamma(elo[k]);
        return logLikelihoodGamma(gamma, pairs, eloToGamma(advantage), eloToGamma(drawElo));
    }

    namespace {

        // ------------------------------------------------------------------
        //  The fit works in natural units: theta = ln(gamma) = elo * ln10/400,
        //  alpha = ln(a), delta = ln(d). For a game with White ahead by x in
        //  theta, with y1 = x + alpha - delta and y2 = x + alpha + delta,
        //
        //      P(White wins)  = s(y1)
        //      P(White loses) = s(-y2)
        //      P(draw)        = s(y2) - s(y1) = s(y2) s(-y1) (1 - d^-2)   (exactly)
        //
        //  with s the logistic function. Every term of the log-likelihood is
        //  then a log-sigmoid, concave in theta, alpha and delta, and stable
        //  at any rating difference. Written as 1 - P(win) - P(loss) the draw
        //  probability cancels to zero once two players are far apart, and its
        //  derivatives become 0/0.
        // ------------------------------------------------------------------

        /// s(y), s(-y), log s(y), log s(-y) from one exp() and one log1p(): these
        /// passes are almost all transcendental functions, and computing each of
        /// the four on its own cost three times as many.
        struct Logistic
        {
            double s, sm, ls, lsm;

            explicit Logistic(double y)
            {
                const double t = std::exp(-std::fabs(y));
                const double inv = 1.0 / (1.0 + t);
                const double l = std::log1p(t);
                if (y >= 0) {
                    s = inv;
                    sm = t * inv;
                    ls = -l;
                    lsm = -y - l;
                } else {
                    s = t * inv;
                    sm = inv;
                    ls = y - l;
                    lsm = -l;
                }
            }
        };

        struct Scalars
        {
            double alpha, delta;
        };

        /// One colour's games: the log-likelihood, and its first and second
        /// derivative in x, added to ll, g, h.
        inline void colourTerms(double x, double w, double dr, double l, const Scalars& m, double logDrawConst,
                                double& ll, double& g, double& h)
        {
            const Logistic e1(x + m.alpha - m.delta), e2(x + m.alpha + m.delta);
            const double s1 = e1.s, s1m = e1.sm, s2 = e2.s, s2m = e2.sm;
            ll += w * e1.ls + l * e2.lsm + dr * (e2.ls + e1.lsm + logDrawConst);
            g += w * s1m - l * s2 + dr * (s2m - s1);
            h += -w * s1 * s1m - l * s2 * s2m - dr * (s2 * s2m + s1 * s1m);
        }

        inline double drawConst(double delta)
        {
            return std::log1p(-std::exp(-2.0 * delta));
        }

        double logLikelihoodTheta(const std::vector<double>& theta, const std::vector<EloPair>& work,
                                  const Scalars& m)
        {
            const double c = drawConst(m.delta);
            double ll = 0, g = 0, h = 0;
            for (const auto& p : work) {
                const double x = theta[p.i] - theta[p.j];
                colourTerms(x, p.wij, p.dij + p.priorDrawIJ, p.lij, m, c, ll, g, h);
                colourTerms(-x, p.wji, p.dji + p.priorDrawJI, p.lji, m, c, ll, g, h);
            }
            return ll;
        }

        /// Connected components of the who-played-whom graph. Ratings are only
        /// determined up to one constant per component, and the conjugate
        /// gradients add an arbitrary one to each (in the study a 42-player
        /// component drifted to 1e15 Elo and lost every digit that matters), so
        /// every step is centred per component.
        int components(std::size_t n, const std::vector<EloPair>& pairs, std::vector<int>& of)
        {
            std::vector<int> parent(n);
            for (std::size_t k = 0; k < n; ++k)
                parent[k] = static_cast<int>(k);
            auto find = [&](int x) {
                while (parent[x] != x)
                    x = parent[x] = parent[parent[x]];
                return x;
            };
            for (const auto& p : pairs)
                parent[find(p.i)] = find(p.j);

            of.assign(n, -1);
            std::vector<int> index(n, -1);
            int count = 0;
            for (std::size_t k = 0; k < n; ++k) {
                const int r = find(static_cast<int>(k));
                if (index[r] < 0) index[r] = count++;
                of[k] = index[r];
            }
            return count;
        }

        void centre(std::vector<double>& v, const std::vector<int>& of, int count)
        {
            std::vector<double> sum(count, 0.0);
            std::vector<int> cnt(count, 0);
            for (std::size_t k = 0; k < v.size(); ++k) {
                sum[of[k]] += v[k];
                ++cnt[of[k]];
            }
            for (std::size_t k = 0; k < v.size(); ++k)
                v[k] -= sum[of[k]] / cnt[of[k]];
        }

        struct NewtonStep
        {
            bool stopped = false;   /// keepWorking went false
            bool moved = false;     /// a step that raised the likelihood was taken
            bool atPrecision = false; /// the step could gain nothing the arithmetic can see
            double fullStep = 0.0;  /// largest change the full Newton step asked for, theta units
            int cgIterations = 0;
        };

        /// One damped Newton step on the ratings and, when they are fitted, the
        /// advantage and the draw parameter together.
        ///
        /// In the ratings the Hessian is minus a weighted graph Laplacian (one weight
        /// per pairing); alpha and delta add two dense rows and columns. The system
        /// is solved by conjugate gradients with a Jacobi preconditioner: each CG
        /// iteration is one pass over the pairings with no exp() and two dot
        /// products for the scalars. Fitting the ratings and the two scalars in turn
        /// instead converged only linearly (the error halved per iteration, since
        /// each moves the other's optimum); together the convergence is quadratic.
        ///
        /// Per game, with z the White player's lead (x or -x), y1 = z + alpha - delta,
        /// y2 = z + alpha + delta, v1 = s(y1)s(-y1), v2 = s(y2)s(-y2), d = e^delta:
        ///   d/dz = d/dalpha : win s(-y1), loss -s(y2), draw s(-y2) - s(y1)
        ///   d/ddelta        : win -s(-y1), loss -s(y2), draw s(-y2) + s(y1) + 2/(d^2 - 1)
        ///   zz = z alpha = alpha alpha : -(w v1 + l v2 + dr (v1 + v2))
        ///   z delta = alpha delta      :  w v1 - l v2 + dr (v1 - v2)
        ///   delta delta                : -(w v1 + l v2 + dr (v1 + v2 + 4 d^2/(d^2 - 1)^2))
        ///
        /// Damped: no rating moves more than 2 theta units (350 Elo) in one step, the
        /// scalars no more than 0.2 (35 Elo) -- from a poor start the full step can
        /// ask for tens of thousands -- and a step is taken only if the likelihood
        /// rises. `ll` is the likelihood at the current point, kept up to date.
        NewtonStep newtonStep(std::vector<double>& theta, Scalars& m, bool fitAdvantage, bool fitDraw,
                              const std::vector<EloPair>& work, const std::vector<int>& comp, int compCount,
                              double cgRelTol, int cgMax, const bool* keepWorking, double& ll)
        {
            NewtonStep r;
            const std::size_t n = theta.size();
            const double c = drawConst(m.delta);
            const double e2 = std::exp(2.0 * m.delta);
            const double drawG = 2.0 / (e2 - 1.0), drawH = 4.0 * e2 / ((e2 - 1.0) * (e2 - 1.0));

            /// gradient and Hessian; the scalars' are kept apart: cross terms in
            /// crossA/crossD (one per player), their own block in gA, gD, hAA, hAD, hDD
            std::vector<double> grad(n, 0.0), diag(n, 0.0), weight(work.size());
            std::vector<double> crossA(fitAdvantage ? n : 0, 0.0), crossD(fitDraw ? n : 0, 0.0);
            const bool fitA = fitAdvantage, fitD = fitDraw; /// in the gradient pass
            double ll0 = 0.0, gA = 0.0, gD = 0.0, hAA = 0.0, hAD = 0.0, hDD = 0.0;
            for (std::size_t k = 0; k < work.size(); ++k) {
                const auto& p = work[k];
                const double x = theta[p.i] - theta[p.j];
                double gz[2], hzz[2], hzd[2];
                for (int side = 0; side < 2; ++side) {
                    const double z = side == 0 ? x : -x;
                    const double w = side == 0 ? p.wij : p.wji;
                    const double dr = side == 0 ? p.dij + p.priorDrawIJ : p.dji + p.priorDrawJI;
                    const double l = side == 0 ? p.lij : p.lji;
                    const Logistic e1(z + m.alpha - m.delta), e2l(z + m.alpha + m.delta);
                    const double v1 = e1.s * e1.sm, v2 = e2l.s * e2l.sm;
                    ll0 += w * e1.ls + l * e2l.lsm + dr * (e2l.ls + e1.lsm + c);
                    gz[side] = w * e1.sm - l * e2l.s + dr * (e2l.sm - e1.s);
                    hzz[side] = -(w * v1 + l * v2 + dr * (v1 + v2));
                    hzd[side] = w * v1 - l * v2 + dr * (v1 - v2);
                    gA += gz[side];
                    gD += -w * e1.sm - l * e2l.s + dr * (e2l.sm + e1.s + drawG);
                    hAA += hzz[side];
                    hAD += hzd[side];
                    hDD += -(w * v1 + l * v2 + dr * (v1 + v2 + drawH));
                }
                const double g = gz[0] - gz[1];                       /// d/dx
                const double h = std::max(-(hzz[0] + hzz[1]), 1e-300); /// -d2/dx2 >= 0: concave
                weight[k] = h;
                grad[p.i] += g;
                grad[p.j] -= g;
                diag[p.i] += h;
                diag[p.j] += h;
                if (fitA) { /// d2/(dtheta_i dalpha), negated as the system is in -H
                    const double t = -(hzz[0] - hzz[1]);
                    crossA[p.i] += t;
                    crossA[p.j] -= t;
                }
                if (fitD) {
                    const double t = -(hzd[0] - hzd[1]);
                    crossD[p.i] += t;
                    crossD[p.j] -= t;
                }
            }
            ll = ll0;

            /// A scalar held at one of its bounds with the gradient pointing out of the
            /// range is left out of this step (with only draws the draw parameter sits
            /// at 800 and asked to go further forever, and the fit never stopped).
            const double bound = 800.0 * kLn10Over400;
            const bool useA = fitAdvantage && !((m.alpha >= bound && gA > 0.0) || (m.alpha <= -bound && gA < 0.0));
            const bool useD = fitDraw && !((m.delta >= bound && gD > 0.0) || (m.delta <= 1e-9 && gD < 0.0));

            /// the system -H [dtheta; da; dd] = [grad; gA; gD], by conjugate gradients
            const double cAA = -hAA, cAD = -hAD, cDD = -hDD;
            const std::size_t m2 = n + 2;
            std::vector<double> x(m2, 0.0), res(m2, 0.0), z(m2), dir(m2), q(m2);
            for (std::size_t k = 0; k < n; ++k)
                res[k] = grad[k];
            res[n] = useA ? gA : 0.0;
            res[n + 1] = useD ? gD : 0.0;

            auto multiply = [&](const std::vector<double>& in, std::vector<double>& out) {
                std::fill(out.begin(), out.end(), 0.0);
                for (std::size_t k = 0; k < work.size(); ++k) {
                    const auto& p = work[k];
                    const double t = weight[k] * (in[p.i] - in[p.j]);
                    out[p.i] += t;
                    out[p.j] -= t;
                }
                const double a = useA ? in[n] : 0.0, d = useD ? in[n + 1] : 0.0;
                double sa = 0.0, sd = 0.0;
                if (useA)
                    for (std::size_t k = 0; k < n; ++k) {
                        out[k] += crossA[k] * a;
                        sa += crossA[k] * in[k];
                    }
                if (useD)
                    for (std::size_t k = 0; k < n; ++k) {
                        out[k] += crossD[k] * d;
                        sd += crossD[k] * in[k];
                    }
                out[n] = useA ? sa + cAA * a + cAD * d : 0.0;
                out[n + 1] = useD ? sd + cAD * a + cDD * d : 0.0;
            };
            auto precondition = [&](const std::vector<double>& in, std::vector<double>& out) {
                for (std::size_t k = 0; k < n; ++k)
                    out[k] = diag[k] > 0.0 ? in[k] / diag[k] : 0.0;
                out[n] = useA && cAA > 0.0 ? in[n] / cAA : 0.0;
                out[n + 1] = useD && cDD > 0.0 ? in[n + 1] / cDD : 0.0;
            };

            precondition(res, z);
            dir = z;
            double rz = 0.0, r0 = 0.0;
            for (std::size_t k = 0; k < m2; ++k) {
                rz += res[k] * z[k];
                r0 += res[k] * res[k];
            }
            if (r0 == 0.0) {
                r.atPrecision = true;
                return r;
            }

            for (int it = 0; it < cgMax; ++it) {
                if (keepWorking && !*keepWorking) {
                    r.stopped = true;
                    return r;
                }
                multiply(dir, q);
                double dq = 0.0;
                for (std::size_t k = 0; k < m2; ++k)
                    dq += dir[k] * q[k];
                if (!(dq > 0.0)) break;
                const double stepLength = rz / dq;
                double rr = 0.0;
                for (std::size_t k = 0; k < m2; ++k) {
                    x[k] += stepLength * dir[k];
                    res[k] -= stepLength * q[k];
                    rr += res[k] * res[k];
                }
                ++r.cgIterations;
                if (!(rr > cgRelTol * cgRelTol * r0)) break;
                precondition(res, z);
                double rz2 = 0.0;
                for (std::size_t k = 0; k < m2; ++k)
                    rz2 += res[k] * z[k];
                if (!(rz2 > 0.0)) break;
                const double beta = rz2 / rz;
                rz = rz2;
                for (std::size_t k = 0; k < m2; ++k)
                    dir[k] = z[k] + beta * dir[k];
            }

            std::vector<double> dTheta(x.begin(), x.begin() + static_cast<std::ptrdiff_t>(n));
            centre(dTheta, comp, compCount);
            const double dA = x[n], dD = x[n + 1];
            double fullRatings = 0.0;
            for (double v : dTheta)
                fullRatings = std::max(fullRatings, std::fabs(v));
            r.fullStep = std::max({ fullRatings, std::fabs(dA), std::fabs(dD) });
            if (!std::isfinite(r.fullStep)) return r;

            /// Predicted gain of the full step, g.dx/2 for a quadratic. When it is
            /// below what a double can resolve in the likelihood, no line search can
            /// succeed: the optimum, to the precision of the arithmetic.
            double gain = 0.0;
            for (std::size_t k = 0; k < n; ++k)
                gain += grad[k] * dTheta[k];
            gain = 0.5 * (gain + (useA ? gA * dA : 0.0) + (useD ? gD * dD : 0.0));
            if (!(gain > 1e-13 * std::fabs(ll0))) {
                r.atPrecision = true;
                return r;
            }

            double step = std::min({ 1.0, 2.0 / std::max(fullRatings, 1e-300),
                                     0.2 / std::max(std::max(std::fabs(dA), std::fabs(dD)), 1e-300) });
            std::vector<double> trial(n);
            for (int bt = 0; bt < 40; ++bt) {
                for (std::size_t k = 0; k < n; ++k)
                    trial[k] = theta[k] + step * dTheta[k];
                Scalars tm = m;
                /// Both are kept within 0..800 Elo (the advantage within +-800), the
                /// range the earlier search used: with only draws, say, the best draw
                /// parameter is infinite (a 42-draw smoke tournament ran it to 61,558).
                if (useA) tm.alpha = std::clamp(m.alpha + step * dA, -bound, bound);
                if (useD) tm.delta = std::clamp(m.delta + step * dD, 1e-9, bound);
                /// strictly higher: an "equal" step changes nothing, and accepting one
                /// kept the fit going forever
                const double trialLl = logLikelihoodTheta(trial, work, tm);
                if (trialLl > ll0) {
                    theta.swap(trial);
                    m = tm;
                    ll = trialLl;
                    r.moved = true;
                    break;
                }
                step *= 0.5;
            }
            if (!r.moved) r.atPrecision = true;
            return r;
        }

        /// Second derivative of the log-likelihood with respect to a player's rating,
        /// accumulated per player: the diagonal of the observed information.
        ///
        /// Treating the players as independent given the others is an approximation --
        /// the exact covariance would need the full matrix inverted, which is players²
        /// and unusable on a database. For a connected pool the off-diagonal terms
        /// are small relative to the diagonal, and the resulting interval is the
        /// standard one quoted for this model.
        void accumulateInformation(const std::vector<double>& gamma, const std::vector<EloPair>& pairs,
                                   double a, double d, std::vector<double>& info)
        {
            std::fill(info.begin(), info.end(), 0.0);

            /// d(log gamma)/d(elo) is a constant, so the information in Elo units is
            /// the information in log-gamma units scaled by it.
            const double scale = kLn10Over400 * kLn10Over400;

            for (const auto& p : pairs) {
                const double gi = gamma[p.i];
                const double gj = gamma[p.j];

                /// Fisher information of a single game, in log-gamma units, is the
                /// variance of the score under the fitted probabilities. For a
                /// three-outcome game the curvature contributed by each side is
                ///     sum_k n_k * p_k * (1 - p_k) style terms; using the standard
                /// Bernoulli-like form p(1-p) of the win and loss branches is what the
                /// normal approximation needs.
                /// Fisher information of one game with respect to a player's
                /// log-strength: sum over outcomes of (dP/dtheta)^2 / P.
                ///
                /// Both win and loss probabilities are logistic in theta, so
                /// dP_w/dtheta = P_w(1-P_w) and dP_l/dtheta = -P_l(1-P_l); the draw
                /// takes whatever is left, and its derivative is minus the sum of the
                /// other two. An earlier version used 4 * var(score) as a stand-in,
                /// which understated the standard error by about a third -- the
                /// synthetic test caught it, because the predicted error came out at
                /// 40 Elo where the observed error against known ratings was 60.
                auto contribute = [&](double ga, double gb, double n) {
                    if (n <= 0.0) return 0.0;
                    const Outcome o = outcomeProbabilities(ga, gb, a, d);
                    const double pw = std::max(o.win, 1e-12);
                    const double pl = std::max(o.loss, 1e-12);
                    const double pd = std::max(o.draw, 1e-12);

                    const double dw = pw * (1.0 - pw);
                    const double dl = -pl * (1.0 - pl);
                    const double dd = -(dw + dl);

                    return n * (dw * dw / pw + dl * dl / pl + dd * dd / pd);
                };

                const double nij = p.wij + p.dij + p.lij + p.priorDrawIJ;
                const double nji = p.wji + p.dji + p.lji + p.priorDrawJI;

                const double cij = contribute(gi, gj, nij);
                const double cji = contribute(gj, gi, nji);

                info[p.i] += (cij + cji) * scale;
                info[p.j] += (cij + cji) * scale;
            }
        }

    } // namespace

    EloResult solveElo(std::size_t playerCount, const std::vector<EloPair>& pairs, const EloOptions& options,
                       const bool* keepWorking)
    {
        EloResult result;
        result.elo.assign(playerCount, options.anchor);
        result.stdError.assign(playerCount, std::numeric_limits<double>::infinity());
        result.lower.assign(playerCount, 0.0);
        result.upper.assign(playerCount, 0.0);
        result.games.assign(playerCount, 0);
        result.advantage = options.advantage;
        result.drawElo = options.drawElo;

        if (playerCount == 0) {
            result.converged = true;
            return result;
        }

        /// Games per player, and a working copy of the pairs carrying the draw
        /// prior. The prior is spread over each player's own games, so a player
        /// with many games is barely moved by it and one with a handful is.
        std::vector<int> games(playerCount, 0);
        for (const auto& p : pairs) {
            const int nij = p.wij + p.dij + p.lij;
            const int nji = p.wji + p.dji + p.lji;
            games[p.i] += nij + nji;
            games[p.j] += nij + nji;
        }
        result.games = games;

        std::vector<EloPair> work = pairs;
        if (options.priorDraws > 0.0) {
            for (auto& p : work) {
                const double n = static_cast<double>(p.wij + p.dij + p.lij + p.wji + p.dji + p.lji);
                if (n <= 0.0) continue;
                const double gi = games[p.i] > 0 ? games[p.i] : 1;
                const double gj = games[p.j] > 0 ? games[p.j] : 1;
                /// Half to each side of the pairing, weighted by how much of each
                /// player's schedule this opponent represents.
                const double share = 0.25 * options.priorDraws * n;
                p.priorDrawIJ += share / gi;
                p.priorDrawJI += share / gj;
            }
        }

        /// The fit, in theta = ln(gamma). Each iteration is one damped Newton step
        /// on the ratings, the advantage and the draw parameter together. It stops
        /// when the full Newton step is below the tolerance, or when no step can
        /// raise the likelihood any more -- the optimum to the precision of the
        /// arithmetic, typically a few 1e-4 Elo, which is where the 1e-5 default
        /// tolerance ends up.
        std::vector<int> comp;
        const int compCount = components(playerCount, work, comp);

        std::vector<double> theta(playerCount, 0.0);
        Scalars m;
        m.alpha = options.advantage * kLn10Over400;
        m.delta = std::clamp(options.drawElo * kLn10Over400, 1e-9, 800.0 * kLn10Over400);

        const double tol = options.tolerance * kLn10Over400;
        double ll = 0.0;
        int iteration = 0;
        /// maxIterations was sized for MM sweeps; Newton needs tens of steps
        const int maxSteps = std::min(options.maxIterations, 500);
        for (; iteration < maxSteps; ++iteration) {
            if (keepWorking && !*keepWorking) break;

            /// inexact Newton: the linear solve need not be more accurate than the
            /// step it serves, so CG starts loose and tightens as the fit closes in
            const double cgRelTol = iteration < 3 ? 1e-2 : 1e-6;
            const auto step = newtonStep(theta, m, options.fitAdvantage, options.fitDraw, work, comp, compCount,
                                         cgRelTol, 100000, keepWorking, ll);
            if (step.stopped) break;
            if (step.atPrecision || step.fullStep < tol) {
                result.converged = true;
                ++iteration;
                break;
            }
        }

        std::vector<double> gamma(playerCount);
        for (std::size_t k = 0; k < playerCount; ++k)
            gamma[k] = std::exp(theta[k]);
        const double a = std::exp(m.alpha);
        const double d = std::exp(m.delta);

        result.iterations = iteration;
        result.advantage = gammaToElo(a);
        result.drawElo = gammaToElo(d);

        /// Shift so the mean of the players who actually played sits on the anchor.
        double mean = 0.0;
        int played = 0;
        for (std::size_t k = 0; k < playerCount; ++k) {
            if (games[k] > 0) {
                mean += gammaToElo(gamma[k]);
                ++played;
            }
        }
        if (played > 0) mean /= played;

        for (std::size_t k = 0; k < playerCount; ++k) {
            result.elo[k] = games[k] > 0 ? gammaToElo(gamma[k]) - mean + options.anchor : options.anchor;
        }

        /// Confidence intervals from the observed information. z for a two-sided
        /// interval: 1.96 at 95%, computed rather than tabulated so any confidence
        /// works.
        std::vector<double> info(playerCount, 0.0);
        accumulateInformation(gamma, work, a, d, info);

        /// Inverse normal CDF (Acklam's rational approximation), accurate to about
        /// 1e-9 -- far beyond what a rating interval needs.
        auto normalQuantile = [](double p) {
            static const double A[]
                    = { -3.969683028665376e+01, 2.209460984245205e+02,  -2.759285104469687e+02,
                        1.383577518672690e+02,  -3.066479806614716e+01, 2.506628277459239e+00 };
            static const double B[] = { -5.447609879822406e+01, 1.615858368580409e+02, -1.556989798598866e+02,
                                        6.680131188771972e+01, -1.328068155288572e+01 };
            static const double C[]
                    = { -7.784894002430293e-03, -3.223964580411365e-01, -2.400758277161838e+00,
                        -2.549732539343734e+00, 4.374664141464968e+00,  2.938163982698783e+00 };
            static const double D[] = { 7.784695709041462e-03, 3.224671290700398e-01, 2.445134137142996e+00,
                                        3.754408661907416e+00 };
            const double pLow = 0.02425;
            if (p < pLow) {
                const double q = std::sqrt(-2 * std::log(p));
                return (((((C[0] * q + C[1]) * q + C[2]) * q + C[3]) * q + C[4]) * q + C[5])
                       / ((((D[0] * q + D[1]) * q + D[2]) * q + D[3]) * q + 1);
            }
            if (p <= 1 - pLow) {
                const double q = p - 0.5, r = q * q;
                return (((((A[0] * r + A[1]) * r + A[2]) * r + A[3]) * r + A[4]) * r + A[5]) * q
                       / (((((B[0] * r + B[1]) * r + B[2]) * r + B[3]) * r + B[4]) * r + 1);
            }
            const double q = std::sqrt(-2 * std::log(1 - p));
            return -(((((C[0] * q + C[1]) * q + C[2]) * q + C[3]) * q + C[4]) * q + C[5])
                   / ((((D[0] * q + D[1]) * q + D[2]) * q + D[3]) * q + 1);
        };

        const double z = normalQuantile(0.5 + 0.5 * options.confidence);

        for (std::size_t k = 0; k < playerCount; ++k) {
            if (games[k] > 0 && info[k] > 0.0) {
                result.stdError[k] = 1.0 / std::sqrt(info[k]);
                result.lower[k] = result.elo[k] - z * result.stdError[k];
                result.upper[k] = result.elo[k] + z * result.stdError[k];
            } else {
                result.stdError[k] = std::numeric_limits<double>::infinity();
                result.lower[k] = result.upper[k] = result.elo[k];
            }
        }

        return result;
    }

} // namespace banksia

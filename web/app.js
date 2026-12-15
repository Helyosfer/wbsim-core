// SPDX-License-Identifier: MIT
// wbsim-core browser demo: controls -> one shot through the WebAssembly build -> tiles, two charts, table.
import { loadWbsim } from "./wbsim_api.mjs";

const $ = (id) => document.getElementById(id);
const SVGNS = "http://www.w3.org/2000/svg";
const W = 900, H = 234, M = { l: 52, r: 16, t: 22, b: 42 };

const fmt = (v, d = 1) => v.toLocaleString("en", { minimumFractionDigits: d, maximumFractionDigits: d });

function niceTicks(lo, hi, n = 5) {
    const span = hi - lo || 1;
    const raw = span / n, mag = 10 ** Math.floor(Math.log10(raw));
    const step = [1, 2, 2.5, 5, 10].map((f) => f * mag).find((s) => s >= raw);
    const min = Math.floor(lo / step) * step, max = Math.ceil(hi / step) * step;
    const out = [];
    for (let v = min; v <= max + step * 1e-9; v += step) out.push(+v.toFixed(10));
    return { ticks: out, max, min };
}

function el(name, attrs = {}, parent) {
    const e = document.createElementNS(SVGNS, name);
    for (const [k, v] of Object.entries(attrs)) e.setAttribute(k, v);
    if (parent) parent.appendChild(e);
    return e;
}

/** Layer bands along the path from the profile: [{from, to, name}] in cm. */
function layerBands(steps, layers) {
    const name = (i) => {
        const l = layers.find((k) => k.index === i);
        return l ? String(l.tissue).replaceAll("_", " ") : i < 0 ? "air" : `layer ${i}`;
    };
    const bands = [];
    for (let i = 0; i < steps.length; ++i) {
        const s = steps[i];
        const at = i === 0 ? 0 : ((steps[i - 1].path + s.path) / 2) * 100;
        if (!bands.length || bands[bands.length - 1].layer !== s.layer) {
            if (bands.length) bands[bands.length - 1].to = at;
            bands.push({ layer: s.layer, from: at, to: at, name: name(s.layer) });
        }
    }
    if (bands.length) bands[bands.length - 1].to = steps[steps.length - 1].path * 100;
    return bands;
}

/** Draws one chart and returns the handles for the shared hover layer. */
function drawChart(host, steps, xMax, { value, mirror, color, label, bands = [], bandLabels = false }) {
    host.textContent = "";
    const svg = el("svg", { viewBox: `0 0 ${W} ${H}`, role: "img", "aria-label": label });
    host.appendChild(svg);
    const xs = niceTicks(0, xMax);
    const vmax = Math.max(1e-9, ...steps.map(value));
    const ys = mirror ? niceTicks(-vmax, vmax, 4) : niceTicks(0, vmax, 4);
    const yLo = mirror ? -Math.max(ys.max, -ys.min) : 0, yHi = mirror ? -yLo : ys.max;
    const x = (v) => M.l + (v / xs.max) * (W - M.l - M.r);
    const y = (v) => H - M.b - ((v - yLo) / (yHi - yLo)) * (H - M.t - M.b);

    if (bands.length > 1) {
        bands.forEach((b, i) => {
            if (i % 2) el("rect", { class: "band", x: x(b.from), y: M.t, width: Math.max(0, x(b.to) - x(b.from)), height: H - M.t - M.b }, svg);
            if (i > 0) el("line", { class: "boundary", x1: x(b.from), x2: x(b.from), y1: M.t, y2: H - M.b }, svg);
            if (bandLabels && x(b.to) - x(b.from) > 48) {
                el("text", { class: "band-label", x: (x(b.from) + x(b.to)) / 2, y: M.t - 7, "text-anchor": "middle" }, svg).textContent = b.name;
            }
        });
    }
    for (const t of ys.ticks) {
        if (t < yLo - 1e-9 || t > yHi + 1e-9) continue;
        el("line", { class: t === 0 ? "axis" : "grid", x1: M.l, x2: W - M.r, y1: y(t), y2: y(t) }, svg);
        el("text", { x: M.l - 8, y: y(t) + 4, "text-anchor": "end" }, svg).textContent = fmt(t, t % 1 ? 1 : 0);
    }
    for (const t of xs.ticks) {
        el("text", { x: x(t), y: H - M.b + 18, "text-anchor": "middle" }, svg).textContent = fmt(t, 0);
    }
    el("text", { x: W - M.r, y: H - 2, "text-anchor": "end" }, svg).textContent = "path length in tissue (cm)";
    if (!mirror) el("line", { class: "axis", x1: M.l, x2: W - M.r, y1: y(0), y2: y(0) }, svg);

    const pts = steps.map((s) => [x(s.path * 100), y(value(s))]);
    if (mirror) {
        const low = steps.map((s) => [x(s.path * 100), y(-value(s))]).reverse();
        const d = "M" + pts.concat(low).map((p) => p.map((n) => n.toFixed(1)).join(",")).join("L") + "Z";
        el("path", { d, fill: color, "fill-opacity": 0.25, stroke: "none" }, svg);
        for (const side of [pts, low]) {
            el("path", { class: "line", stroke: color, d: "M" + side.map((p) => p.map((n) => n.toFixed(1)).join(",")).join("L") }, svg);
        }
    } else {
        el("path", { class: "line", stroke: color, d: "M" + pts.map((p) => p.map((n) => n.toFixed(1)).join(",")).join("L") }, svg);
    }
    const layer = el("g", { visibility: "hidden" }, svg);
    const cross = el("line", { class: "cross", y1: M.t, y2: H - M.b }, layer);
    const dot = el("circle", { class: "dot", r: 5, fill: color }, layer);
    const dot2 = mirror ? el("circle", { class: "dot", r: 5, fill: color }, layer) : null;
    const hit = el("rect", { x: M.l, y: 0, width: W - M.l - M.r, height: H - M.b, fill: "transparent" }, svg);
    return {
        svg, hit, x,
        show(s) {
            const px = x(s.path * 100);
            cross.setAttribute("x1", px); cross.setAttribute("x2", px);
            dot.setAttribute("cx", px); dot.setAttribute("cy", y(value(s)));
            if (dot2) { dot2.setAttribute("cx", px); dot2.setAttribute("cy", y(-value(s))); }
            layer.setAttribute("visibility", "visible");
        },
        hide() { layer.setAttribute("visibility", "hidden"); },
        toPath(clientX) {
            const r = svg.getBoundingClientRect();
            const vx = ((clientX - r.left) / r.width) * W;
            return ((vx - M.l) / (W - M.l - M.r)) * xs.max / 100;
        },
    };
}

function nearest(steps, path) {
    let lo = 0, hi = steps.length - 1;
    while (hi - lo > 1) {
        const mid = (lo + hi) >> 1;
        if (steps[mid].path < path) lo = mid; else hi = mid;
    }
    return Math.abs(steps[lo].path - path) <= Math.abs(steps[hi].path - path) ? steps[lo] : steps[hi];
}

const css = (name) => getComputedStyle(document.documentElement).getPropertyValue(name).trim();

async function main() {
    let wb;
    try {
        wb = await loadWbsim();
    } catch (e) {
        $("projectile-desc").textContent = "Could not load the WebAssembly module: " + e.message;
        return;
    }
    $("version").textContent = `wbsim ${wb.version} (WebAssembly, C interface ABI ${wb.abi})`;
    for (const p of wb.projectiles) $("projectile").add(new Option(p.name, p.name));
    for (const t of wb.tissues) $("tissue").add(new Option(t.replaceAll("_", " "), t));
    $("tissue").value = "gelatin";

    let last = null;
    const presetVelocity = (name) =>
        wb.shoot({ projectile: name, velocity: 0, tissue: "gelatin", length: 0.01, every: 1000 }).result.impact_velocity_m_s;

    const scenarios = {};
    async function scenarioText(name) {
        if (!(name in scenarios)) {
            const res = await fetch(`scenarios/${name}.json`);
            if (!res.ok) throw new Error(`could not load scenarios/${name}.json (${res.status})`);
            scenarios[name] = await res.text();
        }
        return scenarios[name];
    }

    async function run() {
        const target = $("target").value, block = target === "block";
        for (const id of ["projectile", "velocity", "tissue", "length"]) $(id).disabled = !block;
        const opts = {
            projectile: $("projectile").value, velocity: +$("velocity").value, tissue: $("tissue").value,
            length: +$("length").value, every: 4, mcRuns: 200, seed: 1,
        };
        $("velocity-out").textContent = block ? `${opts.velocity} m/s` : "";
        $("tooltip").hidden = true;
        let r, where;
        try {
            if (block) {
                const desc = wb.projectiles.find((p) => p.name === opts.projectile).description;
                $("projectile-desc").textContent = `Preset: ${desc}.`;
                r = wb.shoot(opts);
                where = `the ${fmt(opts.length * 100, 0)} cm block`;
            } else {
                const text = await scenarioText(target);
                $("projectile-desc").textContent = `${JSON.parse(text).description} (examples/scenarios/${target}.json)`;
                r = wb.shootScenario(text, opts);
                where = "the target";
            }
        } catch (e) {
            $("projectile-desc").textContent = e.message;
            return;
        }
        if (target !== $("target").value) return; // a newer selection is already running
        last = r;
        const res = r.result;
        $("t-depth").textContent = `${fmt(res.penetration_depth_m * 100)} cm`;
        const ricochet = (res.bone_events || []).find((e) => e.kind === "ricochet");
        $("t-depth-s").textContent = ricochet
            ? `ricochets off the ${String(res.layers[ricochet.layer]?.tissue ?? "surface").replaceAll("_", " ")} ` +
              `at ${fmt(ricochet.incidence_deg, 0)}° incidence, leaving at ${fmt(ricochet.velocity_after_m_s, 0)} m/s`
            : res.exited ? `exits ${where} at ${fmt(res.residual_velocity_m_s, 0)} m/s` : `stops inside ${where}`;
        $("t-energy").textContent = `${fmt(res.energy_deposited_j, 0)} J`;
        $("t-energy-s").textContent = `${fmt((100 * res.energy_deposited_j) / res.impact_energy_j, 0)} % of ${fmt(res.impact_energy_j, 0)} J at impact`;
        $("t-cavity").textContent = `${fmt(res.max_temporary_cavity_diameter_m * 100)} cm`;
        $("t-cavity-s").textContent = `diameter, at ${fmt(res.max_cavity_depth_m * 100)} cm depth`;
        $("t-mc").textContent = `${fmt(r.mc.depth.p05 * 100)}–${fmt(r.mc.depth.p95 * 100)} cm`;

        const steps = r.steps.length ? r.steps : [{ path: 0, velocity: res.impact_velocity_m_s, yaw: 0, force: 0, cavityRadius: 0 }];
        const xMax = Math.max(1, steps[steps.length - 1].path * 100);
        const bands = layerBands(steps, res.layers || []);
        const bandAt = (s) => bands.find((b) => s.path * 100 <= b.to + 1e-9) || bands[bands.length - 1];
        const charts = [
            drawChart($("chart-energy"), steps, xMax, { value: (s) => s.force / 100, color: css("--s1"), label: "Energy deposited per centimetre along the path", bands, bandLabels: true }),
            drawChart($("chart-cavity"), steps, xMax, { value: (s) => s.cavityRadius * 100, mirror: true, color: css("--s3"), label: "Temporary cavity radius along the path", bands }),
        ];
        const tip = $("tooltip"), box = document.querySelector(".charts");
        for (const c of charts) {
            c.hit.addEventListener("pointermove", (ev) => {
                const s = nearest(steps, c.toPath(ev.clientX));
                charts.forEach((k) => k.show(s));
                const lay = bands.length > 1 && bandAt(s) ? ` · ${bandAt(s).name}` : "";
                tip.innerHTML = `<b>${fmt(s.path * 100)} cm</b> along the path${lay}<br>` +
                    `velocity ${fmt(s.velocity, 0)} m/s · yaw ${fmt(s.yaw, 0)}°<br>` +
                    `energy ${fmt(s.force / 100)} J/cm · cavity ⌀ ${fmt(s.cavityRadius * 200)} cm`;
                tip.hidden = false;
                const b = box.getBoundingClientRect();
                const left = Math.min(ev.clientX - b.left + 14, b.width - tip.offsetWidth - 4);
                tip.style.left = `${Math.max(0, left)}px`;
                tip.style.top = `${ev.clientY - b.top + 14}px`;
            });
            c.hit.addEventListener("pointerleave", () => { charts.forEach((k) => k.hide()); tip.hidden = true; });
        }

        const tbody = $("table").tBodies[0];
        tbody.textContent = "";
        const stride = Math.max(1, Math.round(steps.length / 25));
        for (let i = 0; i < steps.length; i += stride) {
            const s = steps[i];
            tbody.insertRow().innerHTML = `<td>${fmt(s.path * 100)}</td><td>${fmt(s.velocity, 0)}</td>` +
                `<td>${fmt(s.force / 100)}</td><td>${fmt(s.cavityRadius * 200)}</td><td>${fmt(s.yaw, 0)}</td>` +
                `<td>${bandAt(s) ? bandAt(s).name : ""}</td>`;
        }
    }

    $("csv").addEventListener("click", (ev) => {
        if (!last) { ev.preventDefault(); return; }
        const rows = ["path_m,velocity_m_s,yaw_deg,energy_j_per_m,temporary_cavity_radius_m,layer"]
            .concat(last.steps.map((s) => [s.path, s.velocity, s.yaw, s.force, s.cavityRadius, s.layer].join(",")));
        ev.currentTarget.href = URL.createObjectURL(new Blob([rows.join("\n") + "\n"], { type: "text/csv" }));
    });

    let pending = 0;
    const schedule = () => { cancelAnimationFrame(pending); pending = requestAnimationFrame(run); };
    $("projectile").addEventListener("change", () => { $("velocity").value = Math.round(presetVelocity($("projectile").value)); schedule(); });
    for (const id of ["velocity", "tissue", "length", "target"]) $(id).addEventListener("input", schedule);
    matchMedia("(prefers-color-scheme: dark)").addEventListener("change", schedule);
    $("velocity").value = Math.round(presetVelocity($("projectile").value));
    run();
}

main();

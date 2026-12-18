// Only the selected load needs a mesh. Both views index samples by the original relay codes.
function swrGrid(row, bank, inputZ, z) {
  const omega = 2 * Math.PI * row.khz * 1000;
  const r = row.r / 50, x = row.x / 50;
  const susceptance = bank.pf.map(pf => omega * pf * 1e-12 * 50);
  const swr = new Float64Array(128 * 128);
  let min = Infinity;
  for (let l = 0; l < 128; l++) {
    const xl = omega * bank.uh[l] * 1e-6 / 50;
    // From the load toward the radio: series L before OR after the shunt C.
    // Normalized Zin = (r + jt) / D + ja, D = 1 + jb(r + jt).
    const t = x + (z === inputZ ? xl : 0), a = z === inputZ ? 0 : xl;
    for (let c = 0; c < 128; c++) {
      const b = susceptance[c], dr = 1 - b * t, di = b * r;
      // |Zin - 1|² / Re(Zin) = SWR + 1/SWR - 2. Cancel |D|² first.
      const q = ((r - a * di - dr) ** 2 + (t + a * dr - di) ** 2) / r;
      const value = (Math.sqrt(q + 4) + Math.sqrt(q)) ** 2 / 4;
      swr[l * 128 + c] = value;
      min = Math.min(min, value);
    }
  }
  return { ...bank, swr, min, threshold: row.threshold };
}

function decodeWalk(row, walk) {
  const bytes = Uint8Array.from(atob(walk.steps), c => c.charCodeAt(0));
  const words = new DataView(bytes.buffer);
  // Index zero is the starting state; winner 0 means new_match(), not bypass.
  const steps = [{ l: 0, c: 0, z: 0, flips: 0, publications: 0 }];
  let last = 0, flips = 0, publications = 0;
  for (let i = 0; i < bytes.length; i += 4) {
    const word = words.getUint16(i), result = words.getUint16(i + 2);
    const published = !(word & 0x8000);
    if (published) {
      for (let changed = last ^ word; changed; changed &= changed - 1) flips++;
      last = word;
      publications++;
    }
    steps.push({ l: (word >> 7) & 127, c: word & 127, z: (word >> 14) & 1,
      published, failed: !!(result & 0x8000), winner: result & 0x7fff, flips, publications });
  }
  // The firmware may stop before it can put the winning relays back on the air.
  if (row.publications > publications) {
    steps.push({ l: row.l, c: row.c, z: row.z, flips: row.flips, publications: row.publications,
      final: true, winner: steps.at(-1).winner });
  }
  return steps;
}

function landscape(data) {
  const $ = id => document.getElementById(id);
  const dialog = $('landscape'), stage = $('stage'), slider = $('step');
  const canvases = [$('map0'), $('map1')], maps = canvases.map(terrain);
  const defaults = { x: .5, y: .5, zoom: 1, azimuth: .7, elevation: .72 };
  const view = { ...defaults, mode: 'contour', physical: false };
  const limit = (x, low, high) => Math.max(low, Math.min(x, high));
  const ratio = v => (v < 1000 ? v.toFixed(4) : v.toPrecision(4)) + ':1';
  const score = q => grids[q.z].swr[q.l * 128 + q.c];
  const describe = q => {
    const codes = view.physical ? `${data.bank.uh[q.l]} µH · ${data.bank.pf[q.c]} pF` : `L ${q.l} · C ${q.c}`;
    return `Z ${q.z} · ${codes} · ${ratio(score(q))}`;
  };
  let index, row, grids, steps, stages, best, pos, playing = false, animation, redraw;

  function draw() {
    if (!dialog.open) return;
    const step = steps[pos], winner = step.winner ? steps[step.winner] : null;
    const visited = [[], []];
    if ($('showWalk').checked) {
      for (let i = 1; i <= pos; i++) {
        const q = steps[i];
        if (q.published && !q.failed) visited[q.z].push(q);
      }
    }
    maps.forEach((map, z) => map.draw(grids[z], view, {
      visited: visited[z], current: step.z === z && (step.published || step.final) ? step : null,
      winner: winner?.z === z ? winner : null, best: best.z === z ? best : null,
    }));
    $('zoomLevel').value = `${+view.zoom.toFixed(1)}×`;
    $('zoomIn').disabled = view.zoom >= 32;
    $('zoomOut').disabled = view.zoom <= 1;
    slider.value = pos;
    stage.value = stages.findLast(([start]) => start <= pos)[0];
    $('prev').disabled = !pos;
    $('next').disabled = pos === steps.length - 1;
    $('counter').textContent = `Comparison ${Math.min(pos, row.attempts)} / ${row.attempts}`;
    $('cost').textContent = `${step.publications} publications · ${step.flips} flips`;
    $('probeLabel').textContent = !pos ? 'Start · bypass' : step.final ? 'Final placement' :
      !step.published ? `Not switched · ${row.error}` : step.failed ? `Probe failed · ${row.error}` : 'Probe';
    $('probe').textContent = describe(step);
    $('winnerLabel').textContent = winner ? `Search winner · #${step.winner}` : 'Search winner';
    $('winner').textContent = winner ? describe(winner) : '—';
    $('optimum').textContent = describe(best);
  }

  function bookmark() {
    const hash = dialog.open ? `#load=${index + 1}&step=${pos}` : '';
    if (location.hash !== hash) history.replaceState(null, '', location.href.split('#')[0] + hash);
  }
  function pause() {
    playing = false;
    cancelAnimationFrame(animation);
    $('play').textContent = 'Play';
  }
  function seek(n) {
    pause();
    pos = limit(Math.trunc(n) || 0, 0, steps.length - 1);
    draw();
    bookmark();
  }
  $('play').onclick = () => {
    if (playing) return seek(pos);
    if (pos === steps.length - 1) seek(0);
    playing = true;
    $('play').textContent = 'Pause';
    let last = performance.now(), fraction = 0;
    function tick(now) {
      fraction += Math.min(150, now - last) * Number($('speed').value) / 1000;
      last = now;
      if (fraction >= 1) {
        pos += Math.floor(fraction);
        fraction %= 1;
        if (pos >= steps.length - 1) return seek(steps.length - 1);
        draw();
      }
      animation = requestAnimationFrame(tick);
    }
    animation = requestAnimationFrame(tick);
  };
  $('prev').onclick = () => seek(pos - 1);
  $('next').onclick = () => seek(pos + 1);
  slider.oninput = () => { pause(); pos = slider.valueAsNumber; draw(); };
  slider.onchange = () => bookmark();
  stage.onchange = () => seek(Number(stage.value));
  $('backChart').onclick = () => dialog.close();
  dialog.onclose = () => { pause(); bookmark(); };
  dialog.onkeydown = e => {
    if (e.target.matches('select,input') || e.altKey || e.ctrlKey || e.metaKey) return;
    if (e.key === 'ArrowLeft' || e.key === 'ArrowRight') {
      e.preventDefault();
      seek(pos + (e.key === 'ArrowRight' ? 1 : -1));
    }
  };

  function hint() {
    $('cursor').textContent = view.mode === '3d'
      ? 'Drag to rotate both surfaces · Wheel to zoom · Hover for the nearest projected relay state'
      : 'Drag to pan when zoomed · Wheel to zoom · Hover to inspect a relay state';
  }
  function camera(zoom, x = view.x, y = view.y) {
    view.zoom = limit(zoom, 1, 32);
    const margin = .5 / view.zoom;
    view.x = limit(x, margin, 1 - margin);
    view.y = limit(y, margin, 1 - margin);
    cancelAnimationFrame(redraw);
    redraw = requestAnimationFrame(draw);
  }
  function focus(q, zoom) {
    const x = view.physical ? data.bank.pf[q.c] / Math.max(...data.bank.pf) : q.c / 127;
    const y = view.physical ? data.bank.uh[q.l] / Math.max(...data.bank.uh) : q.l / 127;
    camera(zoom, x, y);
  }
  $('zoomOut').onclick = () => camera(view.zoom / 2);
  $('zoomIn').onclick = () => camera(view.zoom * 2);
  $('focusBest').onclick = () => focus(best, 4);
  $('resetView').onclick = () => { Object.assign(view, defaults); draw(); };
  $('showWalk').onchange = draw;
  $('units').onchange = () => {
    // Retain the same central relay state, not the same fraction of the bank.
    const nearest = (values, fraction) => {
      if (!view.physical) return Math.round(fraction * 127);
      const value = fraction * Math.max(...values);
      return values.reduce((i, v, j) => Math.abs(v - value) < Math.abs(values[i] - value) ? j : i, 0);
    };
    const center = { l: nearest(data.bank.uh, view.y), c: nearest(data.bank.pf, view.x) };
    view.physical = $('units').value === 'physical';
    focus(center, view.zoom);
    hint();
  };
  function mode(surface) {
    view.mode = surface ? '3d' : 'contour';
    $('surface').setAttribute('aria-pressed', String(surface));
    $('contour').setAttribute('aria-pressed', String(!surface));
    hint();
    draw();
  }
  $('contour').onclick = () => mode(false);
  $('surface').onclick = () => mode(true);
  const observer = new ResizeObserver(() => { if (dialog.open) camera(view.zoom); });
  canvases.forEach((canvas, z) => {
    observer.observe(canvas);
    const pick = e => {
      const rect = canvas.getBoundingClientRect();
      return maps[z].pick(e.clientX - rect.left, e.clientY - rect.top);
    };
    canvas.onwheel = e => {
      e.preventDefault();
      const q = pick(e), zoom = view.zoom * (e.deltaY < 0 ? 1.4 : 1 / 1.4);
      if (q && e.deltaY < 0) focus(q, zoom);
      else camera(zoom);
    };
    let drag;
    canvas.onpointerdown = e => {
      canvas.setPointerCapture(e.pointerId);
      drag = { x: e.clientX, y: e.clientY, start: { ...view } };
    };
    canvas.onlostpointercapture = () => { drag = null; };
    canvas.onpointerleave = hint;
    canvas.onpointermove = e => {
      if (drag) {
        const dx = e.clientX - drag.x, dy = e.clientY - drag.y, start = drag.start;
        if (view.mode === '3d') {
          view.azimuth = start.azimuth + dx * .012;
          view.elevation = limit(start.elevation + dy * .009, .12, 1.35);
          camera(view.zoom);
        } else {
          camera(view.zoom, start.x - dx / canvas.clientWidth / view.zoom,
            start.y + dy / canvas.clientHeight / view.zoom);
        }
        return;
      }
      const q = pick(e);
      if (!q) return hint();
      $('cursor').textContent = `Z ${z} · L ${q.l} (${data.bank.uh[q.l]} µH) · C ${q.c} (${data.bank.pf[q.c]} pF) · ${ratio(score({ ...q, z }))}`;
    };
  });

  return function open(i, n = 0) {
    index = i;
    row = data.rows[i];
    grids = [0, 1].map(z => swrGrid(row, data.bank, data.inputZ, z));
    const peak = Math.max(...grids[0].swr, ...grids[1].swr);
    const ceiling = 10 ** Math.max(1, Math.ceil(Math.log10(peak)));
    for (const grid of grids) grid.ceiling = ceiling;
    best = { l: row.best_l, c: row.best_c, z: row.best_z };
    steps = decodeWalk(row, data.walks[i]);
    stages = [[0, 'Bypass'], ...data.walks[i].stages];
    if (steps.at(-1).final) stages.push([steps.length - 1, 'Final placement']);
    stage.replaceChildren(...stages.map(([start, name]) =>
      new Option(steps[start].final || !start ? name : `#${start} · ${name}()`, start)));
    slider.max = steps.length - 1;
    slider.disabled = $('play').disabled = steps.length === 1;
    $('loadName').textContent = `${row.khz} kHz · ${row.r.toFixed(3)} ${row.x < 0 ? '−' : '+'} j${Math.abs(row.x).toFixed(3)} Ω`;
    $('loadStatus').textContent = row.error === 'ok' ? row.status : `${row.status} · ${row.error}`;
    $('loadStatus').className = 'badge ' + row.status;
    grids.forEach((grid, z) => {
      $('side' + z).textContent = `Z = ${z} · C at ${z === data.inputZ ? 'input' : 'output'}`;
      $('min' + z).textContent = `Minimum ${ratio(grid.min)}`;
    });
    const levels = [1, row.threshold, 3, 10, 100];
    if (ceiling > 100) levels.push(ceiling);
    $('scale').replaceChildren('SWR', ...levels.map(v => {
      const label = document.createElement('span'), chip = document.createElement('i');
      chip.style.background = terrainColor(v, row.threshold, ceiling);
      label.append(chip, ` ${v >= 10000 ? v.toExponential(0) : v}${v === row.threshold ? ' target' : ''}`);
      return label;
    }));
    $('modelNote').textContent = `Lossless SWR at all 32,768 states · Nominal search limits L ≤ ${row.max_l}, C ≤ ${row.max_c}. ` +
      `Winner returned by each comparison (${data.detector} detector), not necessarily the lowest SWR seen. ` +
      (row.outside ? 'Detector extrapolation used. ' : '') + `End state: ${ratio(row.actual)}.`;
    Object.assign(view, defaults);
    if (!dialog.open) dialog.showModal();
    dialog.scrollTop = 0;
    hint();
    seek(n);
  };
}

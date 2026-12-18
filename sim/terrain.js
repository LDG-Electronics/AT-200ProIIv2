// Fixed colors around the target; the upper decades share a scale across both Z positions.
function terrainColor(swr, threshold, ceiling) {
  const stops = [
    [1, [39, 217, 125]], [threshold, [71, 198, 187]], [3, [48, 139, 212]],
    [10, [83, 92, 187]], [100, [104, 61, 144]], [Math.max(1000, ceiling), [39, 23, 69]],
  ];
  let i = 1;
  while (i < stops.length - 1 && swr > stops[i][0]) i++;
  const [low, a] = stops[i - 1], [high, b] = stops[i];
  const fraction = Math.log(swr / low) / Math.log(high / low);
  return `rgb(${a.map((n, k) => Math.round(n + (b[k] - n) * fraction)).join(',')})`;
}

function terrain(canvas) {
  const ctx = canvas.getContext('2d'), base = document.createElement('canvas');
  const codes = Array.from({ length: 128 }, (_, i) => i);
  const fmt = v => String(+v.toFixed(2));
  let cachedGrid, cachedView, points;

  // The same samples in two different orders. In particular L7 > L8 in µH.
  function axis(values, center, zoom) {
    const max = Math.max(...values);
    const position = values.map(v => (v / max - center) * zoom + .5);
    const order = codes.filter(i => position[i] >= -1e-9 && position[i] <= 1 + 1e-9)
      .sort((a, b) => values[a] - values[b]);
    return { position, order, value: t => max * (center + (t - .5) / zoom) };
  }

  function render(g, w, h, grid, view) {
    const { swr, threshold, ceiling } = grid;
    const cAxis = axis(view.physical ? grid.pf : codes, view.x, view.zoom);
    const lAxis = axis(view.physical ? grid.uh : codes, view.y, view.zoom);
    const cName = view.physical ? 'C (pF)' : 'C', lName = view.physical ? 'L (µH)' : 'L';
    const surface = view.mode === '3d';
    const left = 54, top = 18, width = w - left - 22, height = h - top - 44;
    const ca = Math.cos(view.azimuth), sa = Math.sin(view.azimuth);
    const ce = Math.cos(view.elevation), se = Math.sin(view.elevation);
    const extent = Math.abs(ca) + Math.abs(sa);
    const size = Math.min((w - 84) / extent, (h - 58) / (extent * se + ce));
    const floor = (h - 12 + size * ce) / 2;
    const logMax = Math.log(ceiling);
    function project(x, y, altitude) {
      if (!surface) return { x: left + x * width, y: top + (1 - y) * height };
      const across = (x - .5) * ca - (y - .5) * sa;
      const away = (x - .5) * sa + (y - .5) * ca;
      return { x: w / 2 + size * across, y: floor - size * (away * se + altitude * ce) };
    }
    g.fillStyle = '#0b1119';
    g.fillRect(0, 0, w, h);
    g.font = '11px system-ui';
    g.textAlign = 'center';
    function line(a, b, color, weight = 1) {
      g.beginPath();
      g.moveTo(a.x, a.y);
      g.lineTo(b.x, b.y);
      g.strokeStyle = color;
      g.lineWidth = weight;
      g.stroke();
    }
    const text = (s, x, y) => {
      g.fillStyle = '#afc1d5';
      g.fillText(s, x, y);
    };
    if (surface) {
      // Back walls at powers of ten make height readable even after rotation.
      const farX = sa > 0 ? 1 : 0, farY = ca > 0 ? 1 : 0;
      const decades = Math.round(Math.log10(ceiling));
      for (let i = 0; i <= decades; i += Math.ceil(decades / 6)) {
        const a = project(farX, 1 - farY, i / decades), b = project(farX, farY, i / decades);
        const c = project(1 - farX, farY, i / decades);
        line(a, b, '#294053');
        line(b, c, '#294053');
        const p = a.x < c.x ? a : c;
        text(i < 4 ? 10 ** i : `1e${i}`, p.x - 20, p.y + 4);
      }
      const label = (name, axis) => `${name} ${fmt(axis.value(0))}–${fmt(axis.value(1))}`;
      text(`${label(cName, cAxis)}   ·   ${label(lName, lAxis)}   ·   log SWR`, w / 2, h - 7);
    }

    points = new Array(swr.length);
    const cs = cAxis.order, ls = lAxis.order;
    // Paint far strips first. Along a sightline both ground coordinates are monotone,
    // so ordering the two axes independently works for any height without sorting faces.
    if (surface && sa > 0) cs.reverse();
    if (surface && ca > 0) ls.reverse();
    for (const l of ls) for (const c of cs) {
      const i = l * 128 + c;
      points[i] = project(cAxis.position[c], lAxis.position[l], Math.log(swr[i]) / logMax);
    }
    const levels = [...new Set([1.2, threshold, 2, 3, 5, 10, 30, 100, 300, 1000, 3000, 10000])];
    const contours = levels.map(() => new Path2D());
    for (let y = 1; y < ls.length; y++) for (let x = 1; x < cs.length; x++) {
      const i = ls[y - 1] * 128, j = ls[y] * 128;
      const indices = [i + cs[x - 1], i + cs[x], j + cs[x], j + cs[x - 1]];
      const corners = indices.map(k => points[k]);
      const values = indices.map(k => swr[k]);
      const [a, b, c, d] = corners;
      const mean = (values[0] + values[1] + values[2] + values[3]) / 4;
      g.fillStyle = terrainColor(mean, threshold, ceiling);
      if (surface) {
        g.beginPath();
        g.moveTo(a.x, a.y);
        g.lineTo(b.x, b.y);
        g.lineTo(c.x, c.y);
        g.lineTo(d.x, d.y);
        g.closePath();
        g.fill();
        g.strokeStyle = '#d8edff26';
        g.lineWidth = .5;
        g.stroke();
      } else {
        g.fillRect(d.x, d.y, b.x - a.x + .5, a.y - d.y + .5);
        const lo = Math.min(...values), hi = Math.max(...values);
        for (let k = 0; k < levels.length; k++) {
          const v = levels[k];
          if (lo < v && v <= hi) contour(contours[k], corners, values, v);
        }
      }
    }
    if (surface) {
      const origin = project(0, 0, 0);
      for (const [end, label] of [[project(1, 0, 0), 'C'], [project(0, 1, 0), 'L']]) {
        line(origin, end, '#c0d9eeaa');
        text(label, end.x, end.y + 14);
      }
    } else {
      contours.forEach((path, k) => {
        const target = levels[k] === threshold;
        g.strokeStyle = target ? '#fff' : '#def1ff73';
        g.lineWidth = target ? 1.8 : .75;
        g.stroke(path);
      });
      for (let i = 0; i <= 4; i++) {
        const t = i / 4, a = project(t, 0), b = project(0, t);
        line(a, project(t, 1), '#d1e3ff30');
        line(b, project(1, t), '#d1e3ff30');
        text(fmt(cAxis.value(t)), a.x, a.y + 16);
        g.textAlign = 'right';
        text(fmt(lAxis.value(t)), b.x - 7, b.y + 4);
        g.textAlign = 'center';
      }
      text(cName, left + width / 2, h - 7);
      text(lName, 26, 11);
    }
  }

  // Interpolate crossings in screen space, including both segments in saddle cells.
  function contour(path, corners, values, level) {
    const hits = [];
    for (let i = 0; i < 4; i++) {
      const j = (i + 1) % 4, a = values[i], b = values[j];
      if ((a < level) === (b < level)) continue;
      const t = (level - a) / (b - a), p = corners[i], q = corners[j];
      hits.push({ x: p.x + (q.x - p.x) * t, y: p.y + (q.y - p.y) * t });
    }
    if (hits.length === 4) {
      const center = (values[0] + values[1] + values[2] + values[3]) / 4;
      if ((center < level) !== (values[0] < level)) hits.push(hits.shift());
    }
    for (let i = 0; i < hits.length; i += 2) {
      path.moveTo(hits[i].x, hits[i].y);
      path.lineTo(hits[i + 1].x, hits[i + 1].y);
    }
  }

  function draw(grid, view, marks) {
    const { width, height } = canvas.getBoundingClientRect();
    if (width < 1 || height < 1) return; // ResizeObserver redraws when visible again.
    const dpr = window.devicePixelRatio || 1;
    const key = [width, height, dpr, view.mode, view.physical, view.zoom, view.x, view.y,
      view.azimuth, view.elevation].join('|');
    if (cachedGrid !== grid || cachedView !== key) {
      base.width = canvas.width = Math.round(width * dpr);
      base.height = canvas.height = Math.round(height * dpr);
      const g = base.getContext('2d');
      g.scale(dpr, dpr);
      render(g, width, height, grid, view);
      cachedGrid = grid;
      cachedView = key;
    }
    ctx.setTransform(1, 0, 0, 1, 0, 0);
    ctx.drawImage(base, 0, 0);
    ctx.scale(dpr, dpr);
    const point = q => q && points[q.l * 128 + q.c];
    ctx.beginPath();
    for (const q of marks.visited) {
      const p = point(q);
      if (!p) continue;
      ctx.moveTo(p.x + 2.5, p.y);
      ctx.arc(p.x, p.y, 2.5, 0, 2 * Math.PI);
    }
    ctx.strokeStyle = '#071221';
    ctx.lineWidth = 1;
    ctx.fillStyle = 'white';
    ctx.fill();
    ctx.stroke();
    const star = point(marks.best), winner = point(marks.winner), probe = point(marks.current);
    if (star) {
      ctx.beginPath();
      for (let i = 0; i < 10; i++) {
        const angle = -Math.PI / 2 + i * Math.PI / 5, r = i % 2 ? 6 : 12;
        ctx.lineTo(star.x + r * Math.cos(angle), star.y + r * Math.sin(angle));
      }
      ctx.closePath();
      ctx.fillStyle = '#60edff';
      ctx.fill();
      ctx.stroke();
    }
    if (winner) {
      ctx.save();
      ctx.translate(winner.x, winner.y);
      ctx.rotate(Math.PI / 4);
      ctx.fillStyle = '#ffc45e';
      ctx.fillRect(-5, -5, 10, 10);
      ctx.strokeRect(-5, -5, 10, 10);
      ctx.restore();
    }
    if (probe) {
      ctx.beginPath();
      ctx.arc(probe.x, probe.y, 9, 0, 2 * Math.PI);
      ctx.lineWidth = 4;
      ctx.stroke();
      ctx.strokeStyle = '#ff727b';
      ctx.lineWidth = 2.5;
      ctx.stroke();
    }
  }

  function pick(x, y) {
    let nearest = null, distance = 18 ** 2;
    points.forEach((p, i) => {
      const d = (p.x - x) ** 2 + (p.y - y) ** 2;
      if (d < distance) {
        nearest = { l: i >> 7, c: i & 127 };
        distance = d;
      }
    });
    return nearest;
  }
  return { draw, pick };
}

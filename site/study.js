/* SPDX-License-Identifier: Apache-2.0 */
'use strict';

// No external scripts, persistent identifiers or telemetry.
const $ = selector => document.querySelector(selector);
const all = selector => Array.from(document.querySelectorAll(selector));
const text = (id, value) => { $(id).textContent = value; };
const inner = $('#internal');
const outer = $('#external');
const theme = $('#theme');
const shell = $('#shell');
let data, current = 52, initial = true, playing = false, request = 0;
const clip = (n, lo, hi) => Math.min(hi, Math.max(lo, n));
const frameText = n => 'FRAME ' + String(n).padStart(2, '0');
const mm = v => v.toFixed(3) + ' mm';
const fps = 30;
const photos = [];

function setupPage() {
  theme.hidden = false;
  theme.addEventListener('click', () => {
    const light = document.documentElement.classList.toggle('day');
    theme.setAttribute('aria-pressed', String(light));
  });
  const links = all('.menu a');
  const sections = links.map(link => $(link.hash));
  function setCurrentSection() {
    let index = -1;
    sections.forEach((s, i) => {
      if (s.getBoundingClientRect().top <= shell.offsetHeight + 84) index = i;
    });
    if (window.scrollY + innerHeight > document.documentElement.scrollHeight - 4) index = links.length - 1;
    links.forEach((a, i) => {
      if (index === i && !a.hasAttribute('aria-current')) a.setAttribute('aria-current', 'location');
      if (index !== i) a.removeAttribute('aria-current');
    });
  }
  setCurrentSection();
  document.addEventListener('scroll', setCurrentSection, { passive: true });
  window.addEventListener('resize', setCurrentSection);
  window.addEventListener('hashchange', setCurrentSection);
  window.addEventListener('pageshow', setCurrentSection);
  if ('ResizeObserver' in window) {
    const bounds = new ResizeObserver(setCurrentSection);
    sections.forEach(s => bounds.observe(s));
  }
  for (const video of [outer, inner]) {
    const startButton = document.querySelector('[data-start="' + video.id + '"]');
    video.controls = false;
    startButton.hidden = false;
    const enablePlayer = () => {
      const transfer = document.activeElement === startButton;
      startButton.hidden = true;
      video.controls = true;
      if (transfer) video.focus({ preventScroll: true });
    };
    startButton.onclick = () => {
      enablePlayer();
      video.play().catch(enablePlayer);
    };
    video.addEventListener('play', () => {
      enablePlayer();
      (video === outer ? inner : outer).pause();
      stop();
    });
    function fallback() {
      if (video.dataset.failed) return;
      video.dataset.failed = 'true';
      enablePlayer();
      const msg = document.createElement('p');
      msg.className = 'small';
      msg.textContent = 'This player could not load the film. Use the MP4 link below or explore the still images and measurements.';
      video.after(msg);
    }
    video.addEventListener('error', fallback);
    video.querySelector('source').addEventListener('error', fallback);
  }
  const shots = all('[data-time]');
  for (const b of shots) {
    b.disabled = false;
    b.onclick = () => {
      outer.currentTime = Number(b.dataset.time);
      outer.play().catch(() => { outer.controls = true; });
    };
  }
  outer.addEventListener('timeupdate', () => {
    const i = shots.filter(b => outer.currentTime + 0.00001 >= Number(b.dataset.time)).length - 1;
    shots.forEach((b, k) => k === i ? b.setAttribute('aria-current', 'time') : b.removeAttribute('aria-current'));
  });
  const phases = all('.phases div');
  inner.addEventListener('timeupdate', () => {
    const k = inner.currentTime * fps;
    phases.forEach((el, n) => el.classList.toggle('active', n === (k < 24 ? 0 : k < 72 ? 1 : 2)));
  });
  document.addEventListener('visibilitychange', () => {
    if (document.hidden) { inner.pause(); outer.pause(); stop(); }
  });
  if (!('IntersectionObserver' in window)) return;
  const pauseWhenHidden = new IntersectionObserver(items => {
    for (const item of items) {
      if (item.isIntersecting) continue;
      if (item.target === $('#track')) stop();
      else item.target.pause();
    }
  });
  [inner, outer, $('#track')].forEach(el => pauseWhenHidden.observe(el));
}

function plot(canvas, values, columns, limits, precision, palette) {
  const ctx = canvas.getContext('2d');
  const x = i => 62 + 509 * i / 95;
  const y = z => 16 + 216 * (limits[1] - z) / (limits[1] - limits[0]);
  ctx.setTransform(2, 0, 0, 2, 0, 0);
  ctx.clearRect(0, 0, 600, 285);
  ctx.fillStyle = '#202139';
  ctx.fillRect(x(24), 16, x(72) - x(24), 216);
  ctx.textBaseline = 'middle';
  ctx.textAlign = 'right';
  const compact = innerWidth <= 510 || (innerWidth > 760 && innerWidth < 980);
  ctx.font = (compact ? '21px' : '18px') + ' Consolas, monospace';
  for (let j = 0; j <= 4; j++) {
    const value = limits[0] + j * (limits[1] - limits[0]) / 4;
    ctx.fillStyle = '#c9cce3';
    ctx.fillText(value.toFixed(precision), 51, y(value));
    ctx.fillStyle = '#41435e';
    ctx.fillRect(x(0), y(value), x(95) - x(0), 1);
  }
  ctx.textAlign = 'center';
  ctx.fillStyle = '#d5cde4';
  for (const frame of [0, 23, 52, 72, 95]) ctx.fillText(String(frame), x(frame), 260);
  ctx.font = (compact ? '18px' : '16px') + ' "Segoe UI", sans-serif';
  ctx.fillStyle = '#c5bfdf';
  ctx.fillText('Frame', 24, 260);
  ctx.fillText('Traction', x(35), canvas.id === 'depthPlot' ? 208 : 40);
  ctx.lineJoin = 'round';
  for (const i of [1, 0]) {
    ctx.beginPath();
    ctx.setLineDash(i ? [7, 5] : []);
    ctx.strokeStyle = palette[i];
    ctx.lineWidth = 3;
    values.forEach((row, j) => ctx.lineTo(x(j), y(row[columns[i]])));
    ctx.stroke();
  }
  ctx.fillStyle = '#e5e2f6';
  ctx.fillRect(x(current) - 0.75, 10, 1.5, 223);
  for (const i of [1, 0]) {
    const yy = y(values[current][columns[i]]);
    ctx.beginPath();
    ctx.fillStyle = palette[i];
    ctx.strokeStyle = '#111525';
    ctx.lineWidth = 2;
    if (i === 1) ctx.rect(x(current) - 6, yy - 6, 12, 12);
    else ctx.arc(x(current), yy, 6, 0, Math.PI * 2);
    ctx.fill();
    ctx.stroke();
  }
}

function drawCrop() {
  const ctx = $('#crop').getContext('2d');
  const position = data.TR[current];
  const stroke = (color, width) => {
    ctx.strokeStyle = color;
    ctx.lineWidth = width;
    ctx.stroke();
  };
  ctx.setTransform(2, 0, 0, 2, 0, 0);
  ctx.drawImage(photos[current], 0, 0, 512, 342);
  ctx.beginPath();
  for (let j = 23; j <= current; j++) ctx.lineTo(data.TR[j][0] - 878, data.TR[j][1] - 419);
  stroke('#082b29bc', 4);
  stroke('#78f1cc', 1.8);
  // The fixed ray passes through the pixel center, (1160.5, 584.5).
  ctx.beginPath();
  ctx.rect(271.5, 154.5, 22, 22);
  stroke('#201304', 4.8);
  stroke('#ffdb8f', 2.4);
  ctx.beginPath();
  ctx.arc(position[0] - 878, position[1] - 419, 7, 0, Math.PI * 2);
  stroke('#0a2220', 4.8);
  stroke('#78f1cc', 2.4);
}

function drawFrame(id) {
  current = clip(Math.round(id), 0, 95);
  const row = data.TR[current], jaw = data.JR[current];
  drawCrop();
  text('#frameNo', frameText(current));
  const time = (current / fps).toFixed(2) + ' s';
  text('#clock', time);
  text('#loadStamp', frameText(current) + ' · ' + time);
  $('#seek').value = String(current);
  $('#seek').setAttribute('aria-valuetext', 'Frame ' + current + ' of 95');
  text('#pointZ', mm(row[2]));
  text('#pixelZ', mm(row[3]));
  text('#pixelLabel', row[4] === 203 ? 'Pixel · jaw 203' : 'Pixel · mucosa');
  text('#event', current === 52 ? 'The fixed pixel switches to jaw 203.' :
    current > 52 ? 'The pixel sees the jaw. The point is still visible.' :
    current < 24 ? 'The grasper holds the fold.' :
    Math.floor(row[0]) === 1160 && Math.floor(row[1]) === 584
      ? 'The point still projects inside the reference pixel.' : 'The point moves beyond its original pixel.');
  const delta = row[2] - data.TR[23][2];
  const distance = Math.abs(delta) < 0.0005 ? 'less than 0.001 mm' : mm(Math.abs(delta));
  const change = current === 23 ? 'This frame sets the reference depth for point 78778.' :
    'Relative to frame 23, point 78778 is ' + distance +
      (delta < 0 ? ' closer' : ' farther away') + ' along the optical axis.';
  text('#detail', change + ' The pixel reports the surface first visible at its fixed coordinates.');
  text('#j1', jaw[1].toFixed(3) + ' mN');
  text('#j2', jaw[3].toFixed(3) + ' mN');
  text('#count', String(jaw[0] + jaw[2]));
  text('#split', 'Jaw 203 carries load at ' + jaw[0] + ' sites and jaw 204 at ' + jaw[2] + '.');
  all('[data-frame]').forEach(b => b.setAttribute('aria-pressed', String(+b.dataset.frame === current)));
  plot($('#depthPlot'), data.TR, [2, 3], [18.5, 20.5], 1, ['#78f1cc', '#ffdb8f']);
  plot($('#forcePlot'), data.JR, [1, 3], [33, 37], 0, ['#ccb5ff', '#ff937e']);
}

function stop() {
  if (request) cancelAnimationFrame(request);
  request = 0;
  playing = false;
  text('#play', 'Play');
}
function play() {
  if (playing) { stop(); return; }
  inner.pause();
  outer.pause();
  const first = initial || current === 95 ? 0 : current;
  initial = false;
  drawFrame(first);
  playing = true;
  text('#play', 'Pause');
  const start = performance.now();
  function tick(now) {
    if (!playing) return;
    const n = first + Math.floor(Math.max(0, now - start) * fps / 1000);
    if (n > 95) { drawFrame(95); stop(); return; }
    if (n !== current) drawFrame(n);
    request = requestAnimationFrame(tick);
  }
  request = requestAnimationFrame(tick);
}
function jump(n) {
  stop();
  initial = false;
  drawFrame(n);
}
function setupControls() {
  $('#play').onclick = play;
  $('#seek').oninput = e => jump(+e.target.value);
  all('[data-frame]').forEach(b => { b.onclick = () => jump(+b.dataset.frame); });
  for (const c of [$('#depthPlot'), $('#forcePlot')]) {
    function position(e) {
      const r = c.getBoundingClientRect();
      jump(((e.clientX - r.left) * 600 / r.width - 62) * 95 / 509);
    }
    let touch = null;
    c.onpointerdown = e => {
      if (!e.isPrimary || e.button !== 0) return;
      c.setPointerCapture(e.pointerId);
      if (e.pointerType === 'touch') touch = [e.clientX, e.clientY];
      else position(e);
    };
    c.onpointermove = e => {
      if (!e.isPrimary || !c.hasPointerCapture(e.pointerId)) return;
      if (touch) {
        const dx = Math.abs(e.clientX - touch[0]), dy = Math.abs(e.clientY - touch[1]);
        if (dx < 9 || dx <= dy) return;
        touch = null;
      }
      position(e);
    };
    c.onpointerup = e => {
      if (e.isPrimary && touch && Math.abs(e.clientY - touch[1]) < 9) position(e);
      touch = null;
    };
    c.onpointercancel = () => { touch = null; };
  }
  $('#inspect').onkeydown = e => {
    if (e.ctrlKey || e.metaKey || e.altKey ||
        !e.target.matches('#depthPlot, #forcePlot, [data-frame], #play')) return;
    const to = { ArrowLeft: current - 1, ArrowRight: current + 1, Home: 0, End: 95 };
    if (Object.hasOwn(to, e.key)) { e.preventDefault(); jump(to[e.key]); }
    if (e.key === ' ' && e.target.tagName === 'CANVAS') {
      e.preventDefault();
      if (!e.repeat) play();
    }
  };
}

const posters = new Map();
let stereoIndex = 41, showMarkers = true;
const pairButtons = all('[data-pair]');

function drawPair(id, source) {
  if (!source || id !== stereoIndex) return;
  const readings = data.pairs[id];
  for (const [eye, target] of [$('#eyeA'), $('#eyeB')].entries()) {
    const left = eye === 0 ? 950 : 654, top = 473;
    const [u, v, , object] = readings[eye];
    const g = target.getContext('2d');
    g.drawImage(source, eye * 380, 0, 380, 220, 0, 0, 380, 220);
    if (showMarkers) {
      const hidden = object !== 110;
      g.save();
      g.beginPath();
      g.arc(u - left, v - top, 9, 0, Math.PI * 2);
      if (hidden) g.setLineDash([5, 3]);
      g.strokeStyle = '#102028';
      g.lineWidth = 4;
      g.stroke();
      g.strokeStyle = hidden ? '#ffdb8f' : '#79f8d2';
      g.lineWidth = 2;
      g.stroke();
      g.fillStyle = g.strokeStyle;
      g.beginPath();
      g.arc(u - left, v - top, 1.1, 0, Math.PI * 2);
      g.fill();
      g.restore();
    }
    const status = eye === 0 ? '#seenA' : '#seenB';
    text(status, object === 110 ? 'Visible' : 'Blocked by jaw ' + object);
    $(status).classList.toggle('blocked', object !== 110);
  }
  text('#pairHead', frameText(id));
  const [,, z, first, firstZ] = readings[0];
  const note = first === 203
    ? 'At frame ' + id + ', the left ray meets the jaw ' + mm(z - firstZ) +
      ' in front of the tissue along the optical axis. Only the right eye sees the point.'
    : (id === 42 ? 'At frame 42 the left ray reaches the tissue for the first time. ' :
      'At frame ' + id + ' the tissue remains visible to both cameras. ') +
      'Both eyes see point 84100 at an axial depth of ' + mm(z) + '.';
  if ($('#pairNote').textContent !== note) text('#pairNote', note);
  pairButtons.forEach(b => b.setAttribute('aria-pressed', String(+b.dataset.pair === id)));
  $('#pairControl').dataset.frame = String(id);
}

function choosePair(id) {
  stereoIndex = id;
  drawPair(id, posters.get(id));
}

async function setupPairs() {
  await Promise.all(pairButtons.map(async b => {
    const id = +b.dataset.pair;
    const img = new Image();
    img.src = 'images/pair-' + id + '.webp';
    await img.decode();
    if (img.naturalWidth !== 760 || img.naturalHeight !== 220) throw new Error('Unexpected stereo dimensions');
    posters.set(id, img);
    b.onclick = () => choosePair(id);
    b.onkeydown = e => {
      if (!['ArrowLeft','ArrowRight'].includes(e.key)) return;
      e.preventDefault();
      const sign = e.key === 'ArrowLeft' ? -1 : 1;
      const next = pairButtons[clip(pairButtons.indexOf(b) + sign, 0, pairButtons.length - 1)];
      next.focus({preventScroll:true});
      next.click();
    };
  }));
  $('#marker').onclick = () => {
    showMarkers = !showMarkers;
    text('#marker', showMarkers ? 'Hide markers' : 'Show markers');
    $('#marker').setAttribute('aria-pressed', String(showMarkers));
    choosePair(stereoIndex);
  };
  choosePair(41);
  $('#stereoEntry').hidden = true;
  $('#staticPair').hidden = true;
  $('#pairControl').hidden = false;
}

async function loadJSON(url) {
  const response = await fetch(url, {credentials: 'omit'});
  if (!response.ok) throw new Error('Missing study data');
  return response.json();
}
async function setupTracking() {
  const crops = await loadJSON('data/crops.json');
  if (crops.length !== 96) throw new Error('An incomplete image sequence was returned');
  await Promise.all(crops.map(async (src, i) => {
    const img = new Image();
    img.src = 'data:image/webp;base64,' + src;
    await img.decode();
    if (img.naturalWidth !== 512 || img.naturalHeight !== 342) throw new Error('Unexpected crop size');
    photos[i] = img;
  }));
  setupControls();
  drawFrame(current);
  window.addEventListener('resize', () => drawFrame(current));
  $('#staticTrack').hidden = true;
  $('#inspect').hidden = false;
}
function whenNear(element, task, button, firstControl) {
  const load = async () => {
    const manual = !button.hidden;
    button.disabled = true;
    button.textContent = 'Loading images…';
    try {
      await task();
      if (manual) firstControl.focus({preventScroll: true});
    } catch {
      element.dataset.fallback = 'static';
      button.hidden = false;
      button.disabled = false;
      button.textContent = 'Retry interactive images';
    }
  };
  button.onclick = load;
  if (navigator.connection?.saveData || !('IntersectionObserver' in window)) {
    button.hidden = false;
    return;
  }
  // Do not expand the previous figure above a directly linked section.
  const observer = new IntersectionObserver(items => {
    if (!items[0].isIntersecting) return;
    observer.disconnect();
    load();
  }, {rootMargin: '-90px 0px 260px'});
  observer.observe(element);
}

async function setupFigures() {
  data = await loadJSON('data/sequence.json');
  for (const key of ['TR', 'JR', 'pairs']) {
    if (data[key].length !== 96) throw new Error('Incomplete measurements');
  }
  whenNear($('#track'), setupTracking, $('#loadTrack'), $('#play'));
  whenNear($('#stereo'), setupPairs, $('#loadPairs'), $('[data-pair="41"]'));
}

setupPage();
setupFigures().catch(() => {
  $('#track').dataset.fallback = 'static';
  $('#stereo').dataset.fallback = 'static';
});

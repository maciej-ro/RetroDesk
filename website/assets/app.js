// RetroDesk website: device demo, taskbar Start menu and clock, sounds, screenshot viewer.
(() => {
  const reduce = matchMedia("(prefers-reduced-motion: reduce)").matches;

  // ---- device demo: the real boot log, then the desktop and a few apps ----
  const BOOT = [
    ["RAM", "231 KB free", "0.00"], ["Display", "480x480", "0.04"], ["Clock", "RTC", "0.12"],
    ["Settings", "NVS", "0.00"], ["Touch", "CST9220", "0.23"], ["SD card", "SDHC, 15193 MB", "0.31"],
    ["Battery", "78% (3.98 V)", "0.00"], ["Sound", "speaker + microphone", "0.00"], ["Motion", "QMI8658", "0.00"], ["Bluetooth", "looking for a mouse", "0.09"],
    ["Wi-Fi", "Dom_5G", "0.02"], ["Desktop", "RetroDesk 0.7.0", "0.00"],
  ];
  const SHOTS = [
    ["c6_26_desktop_all", "Desktop"], ["c6_05_start_menu", "Start menu"], ["c6_51_recorder_recording", "Recorder"], ["c6_56_streampad_meetings", "StreamPad"], ["c6_43_music", "Music"], ["c6_47_radio_playing", "Internet Radio"], ["c6_31_flip_focus", "FlipTimer"], ["c6_38_pet", "Pixel the Pet"], ["c6_40_sunrise", "Sunrise alarm"], ["c6_28_pictures_jpeg", "Pictures"],
    ["c6_25_browser_page", "Web"], ["c6_19_breakout", "Breakout"], ["c6_10_files", "Files"],
    ["c6_35_tuner", "Tuner"], ["c6_21b_vscript_hello", "VScript"],
  ];
  const log = document.getElementById("bootlog");
  const bar = document.getElementById("bootbar");
  const boot = document.getElementById("boot");
  const imgs = [document.getElementById("shotA"), document.getElementById("shotB")];
  const caption = document.getElementById("caption");
  const pad = (s, n) => (s + " ".repeat(n)).slice(0, n);

  function line(i) {
    const [name, detail, t] = BOOT[i];
    const li = document.createElement("li");
    li.innerHTML = `<span><span class="ok">[ OK ]</span> ${pad(name, 9)}</span><span class="d"></span><span class="t">${t} s</span>`;
    li.querySelector(".d").textContent = detail;
    log.appendChild(li);
  }

  let cur = 0, front = 0;
  function show(i) {
    const [file, name] = SHOTS[i];
    const next = imgs[1 - front];
    next.onload = () => {
      next.classList.add("on");
      imgs[front].classList.remove("on");
      front = 1 - front;
    };
    next.src = `assets/shots/${file}.png`;
    next.alt = `RetroDesk: ${name}`;
    caption.textContent = name;
  }

  if (reduce) {
    BOOT.forEach((_, i) => line(i));
    boot.classList.add("off");
    show(0);
  } else {
    let i = 0;
    const step = () => {
      if (i < BOOT.length) {
        line(i++);
        bar.style.width = `${(i / BOOT.length) * 100}%`;
        setTimeout(step, 170);
      } else {
        setTimeout(() => {
          boot.classList.add("off");
          show(0);
          setInterval(() => {
            if (document.hidden) return;
            cur = (cur + 1) % SHOTS.length;
            show(cur);
          }, 3600);
        }, 700);
      }
    };
    setTimeout(step, 500);
  }

  // ---- taskbar: Start menu and clock ----
  const startBtn = document.getElementById("startBtn");
  const menu = document.getElementById("startMenu");
  const setMenu = (open) => {
    menu.hidden = !open;
    startBtn.setAttribute("aria-expanded", String(open));
    if (open) menu.querySelector("a").focus();
  };
  startBtn.addEventListener("click", (e) => {
    e.stopPropagation();
    setMenu(menu.hidden);
  });
  menu.addEventListener("click", (e) => { if (e.target.closest("a")) setMenu(false); });
  document.addEventListener("click", (e) => { if (!menu.hidden && !menu.contains(e.target)) setMenu(false); });
  document.addEventListener("keydown", (e) => {
    if (e.key === "Escape" && !menu.hidden) { setMenu(false); startBtn.focus(); }
  });

  const clock = document.getElementById("clock");
  const tick = () => {
    const d = new Date();
    clock.textContent = `${String(d.getHours()).padStart(2, "0")}:${String(d.getMinutes()).padStart(2, "0")}`;
    clock.dateTime = d.toISOString();
  };
  tick();
  setInterval(tick, 10000);

  // ---- sounds ----
  let playing = null;
  document.querySelectorAll("[data-snd]").forEach((b) => {
    b.addEventListener("click", () => {
      if (playing) { playing.pause(); }
      const a = new Audio(`assets/sounds/${b.dataset.snd}.wav`);
      playing = a;
      b.classList.add("playing");
      a.addEventListener("ended", () => b.classList.remove("playing"));
      a.play().catch(() => b.classList.remove("playing"));
      setTimeout(() => b.classList.remove("playing"), 1200);
    });
  });

  // ---- screenshot viewer ----
  const dlg = document.getElementById("viewer");
  const vImg = document.getElementById("viewerImg");
  const vTitle = document.getElementById("viewerTitle");
  document.getElementById("gallery").addEventListener("click", (e) => {
    const b = e.target.closest("button[data-full]");
    if (!b) return;
    const img = b.querySelector("img");
    vImg.src = b.dataset.full;
    vImg.alt = img.alt;
    vTitle.textContent = b.querySelector("span").textContent;
    dlg.showModal();
  });
  document.getElementById("viewerClose").addEventListener("click", () => dlg.close());
  dlg.addEventListener("click", (e) => { if (e.target === dlg) dlg.close(); });
})();

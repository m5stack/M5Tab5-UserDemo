// Both previews use the same logical screen, independent of CSS scale and device pixel ratio.
function bindScreen(target, canvas, ready) {
  let context, image, cancelPointer, output, pending = false;

  // The on-screen device can be much smaller than the emulated LCD. Downsample the
  // completed software frame once, after all its dirty rectangles arrive.
  function present() {
    pending = false;
    const width = Math.min(canvas.width, Math.max(1, Math.round(target.clientWidth * devicePixelRatio)));
    const height = Math.max(1, Math.round(width * canvas.height / canvas.width));
    const display = output.canvas;
    if (display.width !== width || display.height !== height) {
      display.width = width;
      display.height = height;
    }
    output.imageSmoothingQuality = "high";
    output.drawImage(canvas, 0, 0, width, height);
  }

  function paint(buffer, address, x, y, width, height) {
    if (!context) {
      // An existing WebGL canvas cannot acquire a 2D context.
      if (target !== canvas) {
        const display = canvas.cloneNode(false);
        canvas.replaceWith(display);
        output = display.getContext("2d", { alpha: false });
        // Keep the backing image and pointer coordinates at native resolution.
        canvas = canvas.cloneNode(false);
      }
      context = canvas.getContext("2d", { alpha: false });
      ready?.();
    }
    if (image?.data.buffer !== buffer) {
      const pixels = new Uint8ClampedArray(buffer, address, canvas.width * canvas.height * 4);
      image = new ImageData(pixels, canvas.width, canvas.height);
    }
    context.putImageData(image, 0, 0, x, y, width, height);
    if (output && !pending) {
      pending = true;
      queueMicrotask(present);
    }
  }

  function bindPointer(send, down, move, up, cancel) {
    const pointers = [null, null];
    const magic = magicAudio(target);
    function dispatch(kind, event, slot) {
      // Pointer offsets are local to the captured screen, even during a perspective transition.
      const size = getComputedStyle(target);
      const x = Math.floor(event.offsetX * canvas.width / parseFloat(size.width));
      const y = Math.floor(event.offsetY * canvas.height / parseFloat(size.height));
      send(kind, x, y, slot);
    }

    cancelPointer = () => {
      // An offstage board stops receiving frames, so silence it immediately.
      if (magic.active()) magic.pause(true);
      else if (pointers.every(id => id === null)) return;
      for (const id of pointers) {
        if (id !== null && target.hasPointerCapture(id)) target.releasePointerCapture(id);
      }
      pointers.fill(null);
      send(cancel, 0, 0, 0);
    };

    target.addEventListener("pointerdown", event => {
      const slot = pointers.indexOf(null);
      if (slot < 0 || event.button !== 0) return;
      if ((slot || !event.isPrimary) && !magic.active()) return;
      pointers[slot] = event.pointerId;
      target.setPointerCapture(event.pointerId);
      dispatch(down, event, slot);
    });
    target.addEventListener("pointermove", event => {
      const slot = pointers.indexOf(event.pointerId);
      if (slot >= 0) dispatch(move, event, slot);
    });
    target.addEventListener("pointerup", event => {
      const slot = pointers.indexOf(event.pointerId);
      if (slot < 0) return;
      pointers[slot] = null;
      dispatch(up, event, slot);
    });
    for (const kind of ["lostpointercapture", "pointercancel"]) {
      target.addEventListener(kind, event => {
        if (pointers.includes(event.pointerId)) cancelPointer();
      });
    }
    target.addEventListener("contextmenu", event => event.preventDefault());
    window.addEventListener("blur", cancelPointer);
    document.addEventListener("visibilitychange", () => {
      if (document.hidden) cancelPointer();
    });
    return magic;
  }

  return { bindPointer, paint, cancel: () => cancelPointer?.() };
}

function magicAudio(target) {
  let context, buffer, track;
  function unlock() {
    context ??= new AudioContext({ latencyHint: "interactive" });
    context.resume();
  }
  return {
    prepare() {
      // WASM consumes queued touches in the next animation frame. Unlock
      // within the actual gesture on the difficulty picker for mobile Safari.
      target.addEventListener("pointerup", unlock, { once: true });
    },
    active: () => !!track,
    async start(volume) {
      const current = track = {};
      try {
        unlock();
        if (!buffer) {
          const response = await fetch("./canon_in_d.mp3");
          if (!response.ok) throw new Error(response.statusText);
          const decoded = await context.decodeAudioData(await response.arrayBuffer());
          if (track !== current) return;
          buffer = decoded;
        }
        const gain = context.createGain();
        gain.gain.value = volume / 100;
        gain.connect(context.destination);
        const source = current.source = context.createBufferSource();
        source.buffer = buffer;
        source.connect(gain);
        current.start = context.currentTime;
        source.start();
      } catch (error) {
        current.failed = true;
        console.error(error);
      }
    },
    position() {
      if (!track || track.failed) return -1;
      if (!track.source) return 0;
      const stamp = context.getOutputTimestamp?.();
      const output = stamp?.performanceTime > 0
        ? stamp.contextTime + (performance.now() - stamp.performanceTime) / 1000
        : context.currentTime - (context.outputLatency || 0);
      return Math.max(0, (Math.min(context.currentTime, output) - track.start) * 1000);
    },
    pause(paused) {
      if (paused) context?.suspend();
      else context?.resume();
    },
    stop() {
      track?.source?.stop();
      track = null;
      context?.suspend();
    }
  };
}

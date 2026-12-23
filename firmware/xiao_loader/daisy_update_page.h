#pragma once

#include <Arduino.h>

const char daisyUpdatePage[] PROGMEM = R"HTML(<!doctype html>
<html lang="en">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>Daisy Updater</title>
  <style>
    :root { color-scheme: dark; font: 1rem system-ui, sans-serif; }
    body { margin: 0; background: #151819; color: #f5f3eb; }
    main { width: min(32rem, calc(100% - 2rem)); margin: clamp(2rem, 10vh, 6rem) auto; }
    h1 { margin: 0; font-size: clamp(2rem, 8vw, 3.25rem); letter-spacing: -.045em; }
    p { line-height: 1.55; color: #c0c8c2; }
    form, output { display: block; padding: 1.25rem; background: #202623;
      border: 1px solid #435047; border-radius: .8rem; margin-top: 1.3rem; }
    label { display: block; font-weight: 650; margin-bottom: .8rem; }
    input { display: block; width: 100%; font: inherit; }
    ::file-selector-button, button { border: 0; border-radius: .45rem;
      padding: .65rem .9rem; font: inherit; font-weight: 650; cursor: pointer; }
    button { display: block; margin-top: 1rem; background: #c8ec9f; color: #152310; }
    :disabled { opacity: .55; cursor: default; }
    :focus-visible { outline: 2px solid #f3c387; outline-offset: 4px; }
    output { min-height: 1.5rem; white-space: pre-wrap; overflow-wrap: anywhere; }
    output[data-state="rolled-back"], output[data-state="failed"],
    output[data-state="recovery"] { border-color: #e9af71; }
    output[data-state="installed"] { border-color: #c8ec9f; }
  </style>
</head>
<body>
  <main>
    <h1>Daisy Updater</h1>
    <form id="network">
      <label for="ssid">Home Wi-Fi name</label>
      <input id="ssid" name="ssid" maxlength="32" required>
      <label for="password">Wi-Fi password</label>
      <input id="password" name="password" type="password" maxlength="63" autocomplete="off">
      <button type="submit">Join network</button>
      <p id="connection" role="status"></p>
      <label for="pairing">Companion pairing code</label>
      <input id="pairing" readonly>
    </form>
    <form id="upload">
      <label for="firmware">Firmware file</label>
      <input id="firmware" name="firmware" type="file" accept=".bin,application/octet-stream" required>
      <button id="install" type="submit">Upload and install</button>
    </form>
    <output id="status" role="status" aria-live="polite">Checking updater…</output>
  </main>
  <script>
    const form = document.getElementById('upload');
    const file = document.getElementById('firmware');
    const install = document.getElementById('install');
    const status = document.getElementById('status');
    const network = document.getElementById('network');
    const connection = document.getElementById('connection');
    const pairing = document.getElementById('pairing');
    let busy = false;

    function show(state, message) {
      status.dataset.state = state;
      status.textContent = message;
      busy = state === 'busy';
      install.disabled = busy;
      file.disabled = busy;
    }

    async function checkStatus() {
      try {
        const reply = await fetch('/status', {cache: 'no-store'});
        if (!reply.ok) throw new Error('Status unavailable');
        const [state, ...lines] = (await reply.text()).split('\n');
        show(state, lines.join('\n').trim());
        if (busy) setTimeout(checkStatus, 900);
      } catch {
        show('busy', 'Reconnecting to the updater…');
        setTimeout(checkStatus, 1800);
      }
    }

    form.addEventListener('submit', async (event) => {
      event.preventDefault();
      if (busy || !file.files.length) return;
      const data = new FormData(form);
      show('busy', 'Uploading to the ESP32…');
      try {
        const reply = await fetch('/update', {
          method: 'POST', headers: {'X-Daisy-Upload': '1'}, body: data
        });
        if (reply.status === 409) {
          await checkStatus();
        } else if (!reply.ok) {
          show('failed', (await reply.text()).trim());
        } else {
          await checkStatus();
        }
      } catch {
        show('busy', 'Checking whether the upload reached the updater…');
        await checkStatus();
      }
    });
    checkStatus();

    async function showNetwork() {
      try {
        const response = await fetch('/network', {cache: 'no-store'});
        if (!response.ok) return;
        const [address, code] = (await response.text()).split('\n');
        pairing.value = code;
        connection.textContent = address ? 'Connected. Pedal address: ' + address
                                         : 'Home Wi-Fi is disconnected.';
      } catch {
        connection.textContent = 'Reconnecting to Daisy-Updater…';
      }
    }

    network.addEventListener('submit', async (event) => {
      event.preventDefault();
      try {
        const response = await fetch('/network', {
          method: 'POST', headers: {'X-Daisy-Upload': '1'},
          body: new URLSearchParams(new FormData(network))
        });
        connection.textContent = await response.text();
        if (response.ok) {
          document.getElementById('password').value = '';
          setTimeout(showNetwork, 4500);
        }
      } catch {
        connection.textContent = 'Reconnect to Daisy-Updater to check the saved settings.';
      }
    });
    showNetwork();
  </script>
</body>
</html>
)HTML";

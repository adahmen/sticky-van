// Ersatzhinweis ausblenden, sobald der Knopf geladen ist, und die Version zeigen.
customElements.whenDefined('esp-web-install-button').then(() => {
  document.getElementById('laedt').hidden = true;
});
fetch('manifest.json')
  .then(response => response.json())
  .then(manifest => { document.getElementById('version').textContent = 'Version ' + manifest.version; })
  .catch(() => {});

// Designer 2.0 (b2b): autosave. The theme's files are written to a store a second after the last edit and offered back on
// the next visit. A store is {get(), set(value), del()}, all async: memoryStore() for tests, idbStore(name) in the page.
// A failing store (private window, full disk) never breaks editing: the error is kept in `lastError`.

export function memoryStore() {
  let v = null;
  return { get: async () => v, set: async (x) => { v = x; }, del: async () => { v = null; } };
}

export function idbStore(name, key = 'save') {
  const open = () => new Promise((res, rej) => {
    const q = indexedDB.open(name, 1);
    q.onupgradeneeded = () => q.result.createObjectStore('s');
    q.onsuccess = () => res(q.result);
    q.onerror = () => rej(q.error);
  });
  const run = async (mode, f) => {
    const db = await open();
    try {
      return await new Promise((res, rej) => {
        const t = db.transaction('s', mode), r = f(t.objectStore('s'));
        t.oncomplete = () => res(r && r.result);
        t.onerror = t.onabort = () => rej(t.error);
      });
    } finally { db.close(); }
  };
  return { get: () => run('readonly', (s) => s.get(key)), set: (x) => run('readwrite', (s) => s.put(x, key)), del: () => run('readwrite', (s) => s.delete(key)) };
}

// Who a save is of: theme.json's name, author and screens ('' when unreadable). A write of another theme first moves the
// old save to the optional `prev` store, so opening a second theme never costs the first one's work.
export function identityOf(files) {
  try {
    const e = Array.isArray(files) ? (files.find((f) => f[0] === 'theme.json') || [])[1] : files.get('theme.json') && files.get('theme.json').bytes;
    const o = JSON.parse(new TextDecoder().decode(e));
    return JSON.stringify([o.name, o.author, o.screens]);
  } catch { return ''; }
}

export function createAutosave(store, { delay = 1000, now = () => Date.now(), prev = null, onWrite = null } = {}) {
  let timer = null, pending = null, writing = Promise.resolve();
  const keepOld = async (value) => {
    if (!prev) return;
    const old = await store.get();
    if (old && Array.isArray(old.files) && old.files.length && identityOf(old.files) !== identityOf(value.files)) await prev.set(old);
  };
  const write = () => {
    timer = null;
    const value = { savedAt: now(), files: pending }; pending = null;
    writing = writing.then(() => keepOld(value)).then(() => store.set(value)).then(() => { self.lastError = ''; }, (e) => { self.lastError = String((e && e.message) || e); }).then(() => { if (onWrite) onWrite(); });
  };
  const read = async (st) => {
    let v = null;
    try { v = await st.get(); } catch (e) { self.lastError = String((e && e.message) || e); }
    if (!v || !Array.isArray(v.files) || !v.files.length) return null;
    return { savedAt: v.savedAt, files: new Map(v.files.map(([p, b, size]) => [p, { bytes: b, size: size === undefined ? b.length : size }])) };
  };
  const self = {
    lastError: '',
    // Remember `files` (a Map path -> {bytes, size}) and write them once `delay` ms pass without another call.
    schedule(files) {
      pending = [...files].map(([p, e]) => [p, e.bytes.slice(), e.size]);
      if (timer !== null) clearTimeout(timer);
      timer = setTimeout(write, delay);
    },
    // Write a waiting save now instead of after the delay (the page is being hidden or closed).
    flushNow() { if (timer !== null) { clearTimeout(timer); write(); } },
    // Resolves when every write started so far has finished.
    flushed: () => writing,
    // The saved work, {savedAt, files: Map path -> {bytes, size}}, or null.
    restore: () => read(store),
    // The save a different theme replaced, same shape, or null.
    previous: () => (prev ? read(prev) : Promise.resolve(null)),
    // Copy the saved work to Previous save as it is (even for the same theme), before something else replaces it on screen.
    async keepCurrent() {
      self.flushNow();                                 // a write still waiting on the timer is part of the current work
      await writing;
      if (!prev) return;
      try { const old = await store.get(); if (old && Array.isArray(old.files) && old.files.length) await prev.set(old); } catch (e) { self.lastError = String((e && e.message) || e); }
    },
    // Forget the saved work and cancel a write still waiting.
    async clear() {
      if (timer !== null) { clearTimeout(timer); timer = null; }
      pending = null;
      await writing;
      try { await store.del(); if (prev) await prev.del(); } catch (e) { self.lastError = String((e && e.message) || e); }
    },
  };
  return self;
}

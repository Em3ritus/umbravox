// Designer 2.0 (b2b): autosave. The theme's files are written to a store a second after the last edit and offered back on
// the next visit. A store is {get(), set(value), del()}, all async: memoryStore() for tests, idbStore(name) in the page.
// A failing store (private window, full disk) never breaks editing: the error is kept in `lastError`.

export function memoryStore() {
  let v = null;
  return { get: async () => v, set: async (x) => { v = x; }, del: async () => { v = null; } };
}

export function idbStore(name) {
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
  return { get: () => run('readonly', (s) => s.get('save')), set: (x) => run('readwrite', (s) => s.put(x, 'save')), del: () => run('readwrite', (s) => s.delete('save')) };
}

export function createAutosave(store, { delay = 1000, now = () => Date.now() } = {}) {
  let timer = null, pending = null, writing = Promise.resolve();
  const write = () => {
    timer = null;
    const value = { savedAt: now(), files: pending }; pending = null;
    writing = writing.then(() => store.set(value)).then(() => { self.lastError = ''; }, (e) => { self.lastError = String((e && e.message) || e); });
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
    async restore() {
      let v = null;
      try { v = await store.get(); } catch (e) { self.lastError = String((e && e.message) || e); }
      if (!v || !Array.isArray(v.files) || !v.files.length) return null;
      return { savedAt: v.savedAt, files: new Map(v.files.map(([p, b, size]) => [p, { bytes: b, size: size === undefined ? b.length : size }])) };
    },
    // Forget the saved work and cancel a write still waiting.
    async clear() {
      if (timer !== null) { clearTimeout(timer); timer = null; }
      pending = null;
      await writing;
      try { await store.del(); } catch (e) { self.lastError = String((e && e.message) || e); }
    },
  };
  return self;
}

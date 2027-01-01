/* app.js — Interface chat Azatoth 0.1.5 mini
 * Discussions persistantes, mémoire de contexte (~300 jetons), recherche BM25,
 * bibliothèque de code, cache KV de préfixe et résumés automatiques en arrière-plan.
 */
(function () {
  "use strict";
  const $ = (id) => document.getElementById(id);

  const BASE_SYSTEM_PROMPT = [
    "Tu es l'assistant local d'Azatoth 0.1.5 mini (hors ligne, en français).",
    "RÈGLES :",
    "1. Quand l'utilisateur demande une application, une page web ou du code HTML : réponds UNIQUEMENT par UN SEUL fichier HTML complet et autonome (<!DOCTYPE html> ... </html>), CSS dans <style>, JS dans <script>, sans fichiers externes ni explication autour, texte en français.",
    "2. Quand l'utilisateur pose une question simple ou discute sans demander d'application : réponds brièvement et directement en français en utilisant la mémoire et le contexte fournis."
  ].join("\n");

  const MAX_MEM_BYTES = 1200;

  let currentDisc = null;   /* { id, title, createdAt, updatedAt, archived, summary, messages } */
  let discussions = [];     /* metadata list from /api/discussions */
  let memoryText = "";
  let lastHtml = "";
  let abortCtrl = null;
  let busy = false;
  let cacheRestored = false;
  let cacheDirty = true;
  let cacheSaveTimer = null;

  /* Background auto-summary state (low priority, cancelled as soon as user types) */
  let summaryQueue = [];
  let summaryTimer = null;
  let summaryAbortCtrl = null;
  let summarizingId = null;

  window.__azLastMetrics = null;

  function toast(msg) {
    const el = $("toast");
    el.textContent = msg;
    el.hidden = false;
    clearTimeout(toast._t);
    toast._t = setTimeout(() => { el.hidden = true; }, 2600);
  }

  function makeId() {
    return "d-" + Date.now() + "-" + Math.floor(1000 + Math.random() * 9000);
  }

  function shortDate(iso) {
    if (!iso) return "";
    try {
      const d = new Date(iso);
      const pad = (n) => String(n).padStart(2, "0");
      return pad(d.getDate()) + "/" + pad(d.getMonth() + 1) + " " + pad(d.getHours()) + ":" + pad(d.getMinutes());
    } catch (e) { return ""; }
  }

  function buildSystemPrompt() {
    const mem = (memoryText || "").trim();
    if (!mem) return BASE_SYSTEM_PROMPT;
    return BASE_SYSTEM_PROMPT + "\n\nMÉMOIRE DE L'UTILISATEUR (faits à retenir) :\n" + mem;
  }

  function stripThink(s) {
    return (s || "").replace(/^\s*<think>\s*<\/think>\s*/i, "");
  }

  function estimateTokens(str) {
    if (!str) return 0;
    return Math.ceil(str.length / 4);
  }

  function updateMemStats() {
    const val = $("memText").value || "";
    const toks = estimateTokens(val);
    $("memStats").textContent = "~" + toks + " / 300 jetons (" + val.length + " car.)";
  }

  async function loadMemory() {
    try {
      const r = await fetch("/api/memory");
      if (r.ok) {
        memoryText = (await r.text()).slice(0, MAX_MEM_BYTES);
        $("memText").value = memoryText;
        updateMemStats();
      }
    } catch (e) {}
  }

  async function saveMemory(newText, silent) {
    const trimmed = (newText || "").slice(0, MAX_MEM_BYTES);
    const r = await fetch("/api/memory", { method: "POST", body: trimmed });
    if (r.ok) {
      memoryText = trimmed;
      $("memText").value = memoryText;
      updateMemStats();
      cacheDirty = true;
      if (!silent) toast("Mémoire enregistrée");
    } else if (!silent) {
      toast("Erreur d'enregistrement mémoire");
    }
  }

  async function addToMemory(snippet) {
    let clean = stripThink(snippet || "").replace(/\s+/g, " ").trim();
    if (clean.length > 220) clean = clean.slice(0, 220) + "…";
    const note = prompt("Texte à ajouter à la mémoire de contexte :", clean);
    if (!note || !note.trim()) return;
    const prefix = memoryText.trim() ? (memoryText.trim() + "\n- ") : "- ";
    const combined = (prefix + note.trim());
    if (combined.length > MAX_MEM_BYTES) {
      toast("Mémoire pleine (~300 jetons max). Ouvre Mémoire pour faire de la place.");
      openDrawer("mem");
      return;
    }
    await saveMemory(combined, false);
  }

  /* ---------- Discussions persistence & drawer ---------- */

  async function refreshDiscussions() {
    try {
      const r = await fetch("/api/discussions");
      if (r.ok) {
        discussions = await r.json();
        renderDiscussions();
      }
    } catch (e) {}
  }

  async function saveCurrentDisc() {
    if (!currentDisc || !currentDisc.id) return;
    currentDisc.updatedAt = new Date().toISOString();
    try {
      await fetch("/api/discussions/" + encodeURIComponent(currentDisc.id), {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify(currentDisc)
      });
      await refreshDiscussions();
    } catch (e) {}
  }

  async function saveDiscObject(disc) {
    if (!disc || !disc.id) return;
    disc.updatedAt = new Date().toISOString();
    await fetch("/api/discussions/" + encodeURIComponent(disc.id), {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify(disc)
    });
    await refreshDiscussions();
  }

  async function openDiscussion(id) {
    try {
      const r = await fetch("/api/discussions/" + encodeURIComponent(id));
      if (!r.ok) { toast("Discussion introuvable"); return; }
      currentDisc = await r.json();
      if (!Array.isArray(currentDisc.messages)) currentDisc.messages = [];
      $("messages").innerHTML = "";
      lastHtml = "";
      $("btnTester").disabled = true;
      $("btnSauver").disabled = true;
      if (currentDisc.messages.length === 0) {
        addBubble("assistant", "Discussion vide.", false);
      } else {
        for (const m of currentDisc.messages) {
          addBubble(m.role, m.content, true, m.sources || null);
          if (m.role === "assistant") {
            const h = extractHtml(m.content);
            if (h) setHtmlReady(h);
          }
        }
      }
      renderDiscussions();
      closeDrawers();
    } catch (e) {
      toast("Impossible d'ouvrir la discussion");
    }
  }

  function startNewDiscussion(showGreeting) {
    currentDisc = null;
    lastHtml = "";
    $("btnTester").disabled = true;
    $("btnSauver").disabled = true;
    $("nomApp").value = "";
    $("messages").innerHTML = "";
    if (showGreeting !== false) {
      addBubble("assistant", "Nouvelle discussion prête. Décris ton application ou pose ta question.", false);
    }
    renderDiscussions();
  }

  async function renameDiscussion(id, oldTitle) {
    const nt = prompt("Nouveau titre de la discussion :", oldTitle || "");
    if (!nt || !nt.trim()) return;
    const r = await fetch("/api/discussions/" + encodeURIComponent(id));
    if (!r.ok) return;
    const d = await r.json();
    d.title = nt.trim().slice(0, 80);
    await saveDiscObject(d);
    if (currentDisc && currentDisc.id === id) currentDisc.title = d.title;
    toast("Discussion renommée");
  }

  async function toggleArchiveDiscussion(id, archive) {
    const r = await fetch("/api/discussions/" + encodeURIComponent(id));
    if (!r.ok) return;
    const d = await r.json();
    d.archived = !!archive;
    await saveDiscObject(d);
    if (currentDisc && currentDisc.id === id) currentDisc.archived = d.archived;
    toast(archive ? "Discussion archivée" : "Discussion restaurée");
    if (archive && !d.summary && Array.isArray(d.messages) && d.messages.length >= 2) {
      queueSummary(d.id);
    }
  }

  async function deleteDiscussion(id, title) {
    if (!confirm("Déplacer la discussion « " + (title || id) + " » vers la Corbeille ?")) return;
    const r = await fetch("/api/discussions/" + encodeURIComponent(id), { method: "DELETE" });
    if (r.ok) {
      if (currentDisc && currentDisc.id === id) startNewDiscussion(true);
      await refreshDiscussions();
      toast("Discussion déplacée dans la Corbeille");
    }
  }

  function renderDiscItem(meta, container) {
    const item = document.createElement("div");
    item.className = "disc-item" + (currentDisc && currentDisc.id === meta.id ? " current" : "");

    const main = document.createElement("div");
    main.className = "disc-main";
    main.onclick = () => openDiscussion(meta.id);

    const t = document.createElement("div");
    t.className = "disc-title";
    t.textContent = meta.title || "Discussion";

    const m = document.createElement("div");
    m.className = "disc-meta";
    m.textContent = shortDate(meta.updatedAt || meta.createdAt) + " · " + (meta.msgCount || 0) + " msg";
    main.append(t, m);

    if (meta.summary) {
      const s = document.createElement("div");
      s.className = "disc-sum";
      s.textContent = "Résumé : " + meta.summary;
      main.appendChild(s);
    } else if (meta.archived && summarizingId === meta.id) {
      const s = document.createElement("div");
      s.className = "disc-sum";
      s.textContent = "Résumé en cours…";
      main.appendChild(s);
    }

    const acts = document.createElement("div");
    acts.className = "disc-actions";

    const bOpen = document.createElement("button");
    bOpen.textContent = "Ouvrir";
    bOpen.onclick = () => openDiscussion(meta.id);

    const bRen = document.createElement("button");
    bRen.textContent = "Renommer";
    bRen.onclick = () => renameDiscussion(meta.id, meta.title);

    const bMem = document.createElement("button");
    bMem.textContent = "+ Mémoire";
    bMem.onclick = () => addToMemory(meta.summary || meta.title);

    const bArch = document.createElement("button");
    bArch.textContent = meta.archived ? "Restaurer" : "Archiver";
    bArch.onclick = () => toggleArchiveDiscussion(meta.id, !meta.archived);

    const bDel = document.createElement("button");
    bDel.className = "del";
    bDel.textContent = "Supprimer";
    bDel.onclick = () => deleteDiscussion(meta.id, meta.title);

    acts.append(bOpen, bRen, bMem, bArch, bDel);
    item.append(main, acts);
    container.appendChild(item);
  }

  function renderDiscussions() {
    const active = discussions.filter((d) => !d.archived);
    const archived = discussions.filter((d) => d.archived);
    $("discCount").textContent = String(active.length);
    $("archCount").textContent = String(archived.length);

    const dl = $("discList");
    dl.innerHTML = "";
    if (active.length === 0) {
      dl.innerHTML = '<div class="disc-empty">Aucune discussion enregistrée.</div>';
    } else {
      active.forEach((m) => renderDiscItem(m, dl));
    }

    const al = $("archList");
    al.innerHTML = "";
    if (archived.length === 0) {
      al.innerHTML = '<div class="disc-empty">Aucune discussion archivée.</div>';
    } else {
      archived.forEach((m) => renderDiscItem(m, al));
    }
  }

  function openDrawer(which) {
    const isDisc = which === "disc";
    const isMem = which === "mem";
    const discOpen = isDisc && $("drawerDisc").hidden;
    const memOpen = isMem && $("drawerMem").hidden;
    $("drawerDisc").hidden = !discOpen;
    $("drawerMem").hidden = !memOpen;
    $("btnDisc").classList.toggle("active", discOpen);
    $("btnMem").classList.toggle("active", memOpen);
    if (discOpen) refreshDiscussions();
    if (memOpen) loadMemory();
  }

  function closeDrawers() {
    $("drawerDisc").hidden = true;
    $("drawerMem").hidden = true;
    $("btnDisc").classList.remove("active");
    $("btnMem").classList.remove("active");
  }

  /* ---------- Background auto-summaries & disk KV cache save ---------- */

  function cancelBackgroundWork() {
    clearTimeout(summaryTimer);
    clearTimeout(cacheSaveTimer);
    if (summaryAbortCtrl) {
      summaryAbortCtrl.abort();
      summaryAbortCtrl = null;
      summarizingId = null;
    }
  }

  function scheduleIdleTasks() {
    clearTimeout(summaryTimer);
    clearTimeout(cacheSaveTimer);
    if (busy) return;

    if (cacheDirty) {
      cacheSaveTimer = setTimeout(async () => {
        if (busy) return;
        try {
          const r = await fetch("/api/cache/save", { method: "POST" });
          if (r.ok) cacheDirty = false;
        } catch (e) {}
      }, 2500);
    }

    if (summaryQueue.length > 0 && !summaryAbortCtrl) {
      summaryTimer = setTimeout(runNextSummary, 3500);
    }
  }

  function queueSummary(id) {
    if (!summaryQueue.includes(id)) summaryQueue.push(id);
    scheduleIdleTasks();
  }

  async function runNextSummary() {
    if (busy || summaryQueue.length === 0 || summaryAbortCtrl) return;
    const id = summaryQueue[0];
    try {
      const r = await fetch("/api/discussions/" + encodeURIComponent(id));
      if (!r.ok) { summaryQueue.shift(); return; }
      const disc = await r.json();
      if (disc.summary || !Array.isArray(disc.messages) || disc.messages.length < 2) {
        summaryQueue.shift();
        return;
      }
      summarizingId = id;
      renderDiscussions();

      const excerpt = disc.messages.slice(0, 6).map((m) => {
        const c = stripThink(m.content || "");
        return (m.role === "user" ? "U: " : "A: ") + (c.length > 260 ? c.slice(0, 260) + "…" : c);
      }).join("\n");

      summaryAbortCtrl = new AbortController();
      const resp = await fetch("/api/chat", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        signal: summaryAbortCtrl.signal,
        body: JSON.stringify({
          model: "lfm3",
          stream: false,
          cache_prompt: false,
          temperature: 0.2,
          max_tokens: 90,
          messages: [
            { role: "system", content: "Résume cette discussion en 2 phrases courtes en français (faits clés uniquement, pas de code)." },
            { role: "user", content: excerpt }
          ]
        })
      });
      if (resp.ok) {
        const j = await resp.json();
        const sum = stripThink(j.choices && j.choices[0] && j.choices[0].message && j.choices[0].message.content || "").trim();
        if (sum) {
          disc.summary = sum.slice(0, 400);
          await saveDiscObject(disc);
        }
      }
      summaryQueue.shift();
    } catch (e) {
      /* Aborted because user started typing: keep in queue for next idle window */
    } finally {
      summaryAbortCtrl = null;
      summarizingId = null;
      renderDiscussions();
      if (summaryQueue.length > 0 && !busy) scheduleIdleTasks();
    }
  }

  /* ---------- Clipboard, Test, Save, HTML Verification ---------- */

  async function copyText(text) {
    try { await fetch("/api/clipboard", { method: "POST", body: text }); } catch (e) {}
    try {
      if (navigator.clipboard && navigator.clipboard.writeText) {
        await navigator.clipboard.writeText(text);
      }
    } catch (e) {}
    toast("Code copié dans le presse-papier");
  }

  function setHtmlReady(html) {
    lastHtml = html;
    $("btnTester").disabled = !html;
    $("btnSauver").disabled = !html;
    if (html && !$("nomApp").value.trim()) {
      const m = html.match(/<title>([^<]{1,40})<\/title>/i);
      $("nomApp").value = m ? m[1].trim() : "MonApplication";
    }
  }

  async function testHtml(html) {
    const code = html || lastHtml;
    if (!code) return;
    const name = ($("nomApp").value.trim() || "Apercu");
    await fetch("/api/test?name=" + encodeURIComponent(name), { method: "POST", body: code });
    toast("Fenêtre de test ouverte");
  }

  async function saveHtml(html) {
    const code = html || lastHtml;
    if (!code) { toast("Aucun code HTML à enregistrer"); return; }
    let name = $("nomApp").value.trim();
    if (!name) {
      name = prompt("Nom de l'application sur le Bureau :", "MonApplication");
      if (!name) return;
      $("nomApp").value = name.trim();
    }
    const r = await fetch("/api/save?name=" + encodeURIComponent(name), { method: "POST", body: code });
    const j = await r.json();
    if (j.ok) toast("Enregistré sur le Bureau : " + j.name);
    else toast(j.erreur || "Erreur d'enregistrement");
  }

  function extractHtml(raw) {
    const clean = stripThink(raw);
    const fenced = clean.match(/```(?:html)?\s*([\s\S]*?)```/i);
    const candidate = fenced ? fenced[1].trim() : clean.trim();
    const start = candidate.search(/<!doctype\s+html|<html[\s>]/i);
    if (start >= 0) {
      const end = candidate.toLowerCase().lastIndexOf("</html>");
      if (end >= 0) return candidate.slice(start, end + 7);
      return candidate.slice(start);
    }
    return "";
  }

  function looksLikeAppRequest(q) {
    return /\b(appli|application|page web|site|html|css|js|javascript|compteur|chronom|calculatrice|formulaire|jeu|horloge|minuteur|tableau|convertisseur|todo|liste de taches|cr[eé]e|refais|fabrique|code)\b/i.test(q);
  }

  function validateHtml(html) {
    if (!html) return "Aucun document HTML détecté (il manque <!DOCTYPE html> et <html>).";
    if (!/<\/html>/i.test(html)) return "Document HTML incomplet : balise </html> manquante.";
    if (/<link[^>]+rel\s*=\s*["']?stylesheet/i.test(html)) {
      return "Feuille de style externe interdite (<link rel=\"stylesheet\">). Mets tout le CSS dans <style>.";
    }
    if (/<script[^>]+\bsrc\s*=/i.test(html)) {
      return "Script externe interdit (<script src=...>). Mets tout le JS dans <script>.";
    }
    const scriptRe = /<script(?:\s[^>]*)?>([\s\S]*?)<\/script>/gi;
    let m;
    while ((m = scriptRe.exec(html)) !== null) {
      const js = m[1].trim();
      if (!js) continue;
      try {
        new Function(js);
      } catch (e) {
        return "Erreur de syntaxe JavaScript : " + (e && e.message ? e.message : String(e));
      }
    }
    return null;
  }

  function checkRuntime(html) {
    return new Promise((resolve) => {
      let done = false;
      const iframe = document.createElement("iframe");
      iframe.setAttribute("sandbox", "allow-scripts");
      iframe.style.cssText = "position:fixed;left:-9999px;top:-9999px;width:640px;height:480px;visibility:hidden;pointer-events:none;";

      function finish(err) {
        if (done) return;
        done = true;
        window.removeEventListener("message", onMsg);
        clearTimeout(timer);
        if (iframe.parentNode) iframe.parentNode.removeChild(iframe);
        resolve(err);
      }

      function onMsg(ev) {
        if (ev.source !== iframe.contentWindow || !ev.data || typeof ev.data !== "object") return;
        if (ev.data.__azErr) finish("Erreur d'exécution JavaScript : " + ev.data.__azErr);
        else if (ev.data.__azOk) finish(null);
      }

      const shim = "<script>(function(){var s=false;function e(m){if(s)return;s=true;try{parent.postMessage({__azErr:String(m)},\"*\");}catch(_){}}window.alert=function(){};window.confirm=function(){return true;};window.prompt=function(){return \"\";};window.onerror=function(msg,src,line){e(msg+(line?\" (ligne \"+line+\")\":\"\"));return true;};window.addEventListener(\"unhandledrejection\",function(ev){var r=ev.reason;e(r&&r.message?r.message:String(r));});window.addEventListener(\"load\",function(){setTimeout(function(){if(!s)try{parent.postMessage({__azOk:true},\"*\");}catch(_){}},250);});})();<\/script>";
      let injected;
      if (/<head[^>]*>/i.test(html)) injected = html.replace(/<head[^>]*>/i, (m) => m + shim);
      else if (/<html[^>]*>/i.test(html)) injected = html.replace(/<html[^>]*>/i, (m) => m + shim);
      else injected = shim + html;

      window.addEventListener("message", onMsg);
      const timer = setTimeout(() => finish(null), 1500);
      iframe.srcdoc = injected;
      document.body.appendChild(iframe);
    });
  }

  async function verifyCode(html) {
    const syntaxErr = validateHtml(html);
    if (syntaxErr) return syntaxErr;
    return await checkRuntime(html);
  }

  /* ---------- Message rendering ---------- */

  function renderMessageContent(bulle, rawText, noteText, noteClass) {
    const text = stripThink(rawText);
    bulle.innerHTML = "";
    const parts = [];
    const re = /```([a-zA-Z0-9_-]*)\n?([\s\S]*?)```/g;
    let last = 0, m;
    while ((m = re.exec(text)) !== null) {
      if (m.index > last) parts.push({ type: "text", val: text.slice(last, m.index) });
      parts.push({ type: "code", lang: m[1] || "html", val: m[2] });
      last = re.lastIndex;
    }
    if (last < text.length) parts.push({ type: "text", val: text.slice(last) });

    if (parts.length === 1 && parts[0].type === "text" && /<!doctype\s+html|<html[\s>]/i.test(text)) {
      parts[0] = { type: "code", lang: "html", val: text.trim() };
    }

    parts.forEach((p) => {
      if (p.type === "text") {
        const t = p.val.trim();
        if (!t) return;
        const div = document.createElement("div");
        div.textContent = t;
        bulle.appendChild(div);
      } else {
        const box = document.createElement("div");
        box.className = "code-box";
        const bar = document.createElement("div");
        bar.className = "code-bar";
        const lang = document.createElement("span");
        lang.className = "lang";
        lang.textContent = p.lang || "code";
        const bCopy = document.createElement("button");
        bCopy.textContent = "Copier";
        bCopy.onclick = () => copyText(p.val);
        bar.append(lang, bCopy);

        const maybeHtml = extractHtml(p.val);
        if (maybeHtml) {
          const bTest = document.createElement("button");
          bTest.textContent = "Tester";
          bTest.onclick = () => testHtml(maybeHtml);
          const bSave = document.createElement("button");
          bSave.textContent = "Enregistrer";
          bSave.onclick = () => saveHtml(maybeHtml);
          bar.append(bTest, bSave);
        }

        const pre = document.createElement("pre");
        pre.textContent = p.val;
        box.append(bar, pre);
        bulle.appendChild(box);
      }
    });

    if (noteText) {
      const note = document.createElement("div");
      note.className = "status-note " + (noteClass || "");
      note.textContent = noteText;
      bulle.appendChild(note);
    }
    $("messages").scrollTop = $("messages").scrollHeight;
  }

  function addBubble(role, text, withTools, sources) {
    const wrap = document.createElement("div");
    wrap.className = "msg " + role;
    const bulle = document.createElement("div");
    bulle.className = "bulle";
    if (role === "user") bulle.textContent = text;
    else renderMessageContent(bulle, text);
    wrap.appendChild(bulle);

    if (sources && sources.length > 0) {
      const badge = document.createElement("div");
      badge.className = "ctx-badge";
      badge.textContent = "Contexte : " + sources.map((s) => s.title + (s.type === "app" ? " (appli)" : " (discussion)")).join(", ");
      wrap.appendChild(badge);
    }

    if (withTools !== false) {
      const tools = document.createElement("div");
      tools.className = "msg-tools";
      const bMem = document.createElement("button");
      bMem.className = "msg-mem-btn";
      bMem.textContent = "+ Ajouter à la mémoire";
      bMem.onclick = () => addToMemory(bulle._rawText || text);
      tools.appendChild(bMem);
      wrap.appendChild(tools);
    }

    bulle._rawText = text;
    $("messages").appendChild(wrap);
    $("messages").scrollTop = $("messages").scrollHeight;
    return bulle;
  }

  /* ---------- Streaming completion with TTFT measurement & cache_prompt ---------- */

  async function streamCompletion(messages, bulle) {
    abortCtrl = new AbortController();
    const tStart = performance.now();
    let tFirst = 0;

    const res = await fetch("/api/chat", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      signal: abortCtrl.signal,
      body: JSON.stringify({
        model: "lfm3",
        messages,
        stream: true,
        cache_prompt: true,
        temperature: 0.25,
        max_tokens: 2400
      })
    });
    if (!res.ok) throw new Error("Serveur IA indisponible (" + res.status + ")");

    const reader = res.body.getReader();
    const dec = new TextDecoder("utf-8");
    let buf = "";
    let full = "";

    while (true) {
      const { done, value } = await reader.read();
      if (done) break;
      buf += dec.decode(value, { stream: true });
      const lines = buf.split("\n");
      buf = lines.pop() || "";
      for (const line of lines) {
        const l = line.trim();
        if (!l.startsWith("data:")) continue;
        const payload = l.slice(5).trim();
        if (payload === "[DONE]") continue;
        try {
          const obj = JSON.parse(payload);
          const tok = obj.choices && obj.choices[0] && obj.choices[0].delta && obj.choices[0].delta.content;
          if (tok) {
            if (!tFirst) tFirst = performance.now();
            full += tok;
            bulle.textContent = stripThink(full);
            $("messages").scrollTop = $("messages").scrollHeight;
          }
        } catch (e) {}
      }
    }
    const tEnd = performance.now();
    window.__azLastMetrics = {
      ttftMs: tFirst ? Math.round(tFirst - tStart) : Math.round(tEnd - tStart),
      totalMs: Math.round(tEnd - tStart),
      chars: full.length
    };
    return stripThink(full);
  }

  /* ---------- Send prompt ---------- */

  async function sendPrompt() {
    const q = $("question").value.trim();
    if (!q || busy) return;
    cancelBackgroundWork();
    $("question").value = "";
    busy = true;
    $("btnEnvoyer").disabled = true;
    $("btnStop").hidden = false;

    if (!currentDisc) {
      const now = new Date().toISOString();
      currentDisc = {
        id: makeId(),
        title: q.slice(0, 60),
        createdAt: now,
        updatedAt: now,
        archived: false,
        summary: "",
        messages: []
      };
    }

    /* Fast local BM25 retrieval + code library (< 1 ms in C) */
    let retCtx = "";
    let retSources = [];
    try {
      const rr = await fetch("/api/retrieve", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ query: q, excludeId: currentDisc.id })
      });
      if (rr.ok) {
        const rj = await rr.json();
        retCtx = rj.context || "";
        retSources = rj.sources || [];
      }
    } catch (e) {}

    addBubble("user", q, true, retSources);
    currentDisc.messages.push({ role: "user", content: q, sources: retSources });
    saveCurrentDisc(); /* fire-and-forget while LLM starts */

    const bulle = addBubble("assistant", "…", true);

    try {
      /* Stable prefix = system prompt + memory (never contains dynamic retrieval!) */
      const sysPrompt = buildSystemPrompt();
      const recent = currentDisc.messages.slice(-6, -1).map((m) => ({ role: m.role, content: m.content }));
      const userPayload = retCtx
        ? ("[Contexte retrouvé]\n" + retCtx + "\n\n[Demande]\n" + q)
        : q;
      const msgs = [
        { role: "system", content: sysPrompt },
        ...recent,
        { role: "user", content: userPayload }
      ];

      let reply = await streamCompletion(msgs, bulle);
      bulle._rawText = reply;

      const html = extractHtml(reply);
      const shouldVerify = Boolean(html) || looksLikeAppRequest(q);

      if (!shouldVerify) {
        currentDisc.messages.push({ role: "assistant", content: reply });
        renderMessageContent(bulle, reply);
        await saveCurrentDisc();
      } else {
        const err = await verifyCode(html);
        if (!err) {
          currentDisc.messages.push({ role: "assistant", content: reply });
          setHtmlReady(html);
          renderMessageContent(bulle, reply, "Code vérifié (HTML complet, JS valide sans erreur).", "ok");
          await saveCurrentDisc();
        } else {
          renderMessageContent(bulle, reply, "Erreur détectée (" + err + "). Correction automatique…", "");
          const fixMsgs = [
            { role: "system", content: sysPrompt },
            { role: "user", content: userPayload },
            { role: "assistant", content: reply },
            { role: "user", content: "Corrige cette erreur : " + err + "\nRenvoie UNIQUEMENT le fichier HTML complet corrigé, sans aucune explication." }
          ];
          const fixBulle = addBubble("assistant", "Correction en cours…", true);
          const fixedReply = await streamCompletion(fixMsgs, fixBulle);
          fixBulle._rawText = fixedReply;
          const fixedHtml = extractHtml(fixedReply);
          const fixedErr = await verifyCode(fixedHtml);
          currentDisc.messages.push({ role: "assistant", content: fixedReply });
          if (fixedHtml) setHtmlReady(fixedHtml);
          else if (html) setHtmlReady(html);
          renderMessageContent(
            fixBulle,
            fixedReply,
            fixedErr ? ("Attention : " + fixedErr) : "Correction réussie (HTML complet, JS valide sans erreur).",
            fixedErr ? "err" : "ok"
          );
          await saveCurrentDisc();
        }
      }
    } catch (e) {
      if (e.name === "AbortError") {
        bulle.textContent = (bulle.textContent || "") + "\n[Arrêté]";
      } else {
        renderMessageContent(bulle, "", "Erreur : " + e.message, "err");
      }
    } finally {
      busy = false;
      abortCtrl = null;
      $("btnEnvoyer").disabled = false;
      $("btnStop").hidden = true;
      scheduleIdleTasks();
    }
  }

  /* ---------- Status polling & KV cache restore ---------- */

  async function pollStatus() {
    try {
      const r = await fetch("/api/status");
      const j = await r.json();
      const el = $("etat");
      if (j.ready) {
        el.textContent = "IA prête";
        el.className = "badge ok";
        if (!cacheRestored && j.cacheExists) {
          cacheRestored = true;
          fetch("/api/cache/restore", { method: "POST" }).catch(() => {});
        }
      } else {
        el.textContent = "Chargement IA…";
        el.className = "badge wait";
      }
      if (j.keyboard) {
        document.querySelectorAll(".kb-btn").forEach((b) => {
          b.classList.toggle("active", b.dataset.kb === j.keyboard);
        });
      }
    } catch (e) {
      $("etat").textContent = "Hors ligne";
      $("etat").className = "badge err";
    }
  }

  /* ---------- Events ---------- */

  $("btnEnvoyer").onclick = sendPrompt;
  $("btnStop").onclick = () => { if (abortCtrl) abortCtrl.abort(); };
  $("btnTester").onclick = () => testHtml();
  $("btnSauver").onclick = () => saveHtml();
  $("btnEffacer").onclick = () => startNewDiscussion(true);
  $("btnNewTop").onclick = () => { closeDrawers(); startNewDiscussion(true); };
  $("btnDisc").onclick = () => openDrawer("disc");
  $("btnDiscClose").onclick = closeDrawers;
  $("btnDiscNew").onclick = () => { closeDrawers(); startNewDiscussion(true); };
  $("btnMem").onclick = () => openDrawer("mem");
  $("btnMemClose").onclick = closeDrawers;
  $("btnMemSave").onclick = () => saveMemory($("memText").value, false);
  $("memText").addEventListener("input", updateMemStats);
  $("btnAbout").onclick = () => { $("aboutModal").hidden = false; };
  $("btnCloseAbout").onclick = () => { $("aboutModal").hidden = true; };

  $("question").addEventListener("input", () => {
    /* Cancel background summary immediately so user never waits */
    cancelBackgroundWork();
  });

  $("question").addEventListener("keydown", (e) => {
    if (e.key === "Enter" && !e.shiftKey) {
      e.preventDefault();
      sendPrompt();
    }
  });

  document.addEventListener("keydown", (e) => {
    if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === "s") {
      e.preventDefault();
      saveHtml();
    }
  });

  document.querySelectorAll(".kb-btn").forEach((btn) => {
    btn.onclick = async () => {
      const kb = btn.dataset.kb;
      await fetch("/api/keyboard", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ keyboard: kb })
      });
      document.querySelectorAll(".kb-btn").forEach((b) => b.classList.toggle("active", b === btn));
      toast("Clavier : " + kb.toUpperCase());
    };
  });

  loadMemory();
  refreshDiscussions();
  pollStatus();
  setInterval(pollStatus, 3000);
})();

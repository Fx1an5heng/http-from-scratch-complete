"use strict";

const element = (id) => document.getElementById(id);
const auth = element("auth");
const studio = element("studio");
const question = element("question");
const messages = element("messages");
let creating = false;
let selected = null;
let history = [];
let topics = [];
let nextTopic = null;
let busy = false;
const modelSelector = element("model");
let defaultModel = "";
let media = {};
let imageUpload = null;

async function api(path, data, signal) {
  const options = data === undefined ? {} : {
    method: "POST",
    headers: {"Content-Type": "application/json"},
    body: JSON.stringify(data)
  };
  const result = await fetch("/api" + path, {...options, signal});
  const payload = await result.json().catch(() => ({}));
  if (!result.ok) {
    const error = new Error(payload.error || "请求失败（" + result.status + "）");
    error.status = result.status;
    throw error;
  }
  return payload;
}

function showLogin() {
  studio.hidden = true;
  auth.hidden = false;
  selected = null;
  history = [];
  topics = [];
  nextTopic = null;
  clearImageSelection();
  const player = element("playback");
  player.removeAttribute("src");
  player.load();
  player.hidden = true;
}

function render(draft = "", generating = false) {
  element("topic").textContent = selected?.title || "新对话";
  element("welcome").hidden = Boolean(selected);

  const visible = draft ? [...history, {role: "user", content: draft}] : history;
  messages.replaceChildren();
  for (const entry of visible) {
    const item = document.createElement("li");
    item.dataset.role = entry.role;
    const author = document.createElement("strong");
    author.textContent = entry.role === "user" ? "你" : "研习助手";
    const body = document.createElement("p");
    body.textContent = entry.content;
    item.append(author, body);
    if (entry.role === "assistant" && media.speech) {
      const play = document.createElement("button");
      play.type = "button";
      play.className = "link-button";
      play.textContent = "合成语音";
      play.onclick = () => work(() => speak(entry.content));
      item.append(play);
    }
    if (!generating && entry === visible.at(-1) && entry.role === "user") {
      const retry = document.createElement("button");
      retry.type = "button";
      retry.className = "link-button";
      retry.textContent = "重试";
      retry.onclick = () => work(() => generateReply(selected.conversation_id, "", modelSelector.value));
      item.append(retry);
    }
    messages.append(item);
  }
  const list = element("conversations");
  list.replaceChildren();
  for (const topic of topics) {
    const item = document.createElement("li");
    const button = document.createElement("button");
    button.type = "button";
    button.textContent = topic.title;
    button.title = topic.title;
    if (topic.conversation_id === selected?.conversation_id) button.setAttribute("aria-current", "true");
    button.onclick = () => work(async () => {
      await openTopic(topic.conversation_id);
      question.value = "";
    });
    item.append(button);
    list.append(item);
  }
  element("more").hidden = !nextTopic;
  const scroll = element("scroll-area");
  scroll.scrollTop = scroll.scrollHeight;
}

async function work(fn) {
  if (busy) return;
  busy = true;
  element("chat-status").textContent = "";
  element("send").disabled = true;
  try {
    await fn();
    element("chat-status").textContent = "";
  } catch (error) {
    if (error.status === 401) showLogin();
    else element("chat-status").textContent = error.message;
  } finally {
    render();
    busy = false;
    element("send").disabled = false;
  }
}

async function loadTopics(cursor) {
  const page = await api("/conversations" + (cursor ? "?after=" + encodeURIComponent(cursor) : ""));
  topics = cursor ? topics.concat(page.conversations) : page.conversations;
  nextTopic = page.next_after;
}

async function openTopic(id) {
  const path = "/conversations/" + encodeURIComponent(id);
  const first = await api(path);
  const loaded = first.messages;
  let cursor = first.next_after;
  while (cursor !== null) {
    const next = await api(path + "?after=" + cursor);
    loaded.push(...next.messages);
    cursor = next.next_after;
  }
  selected = {conversation_id: first.conversation_id, title: first.title};
  modelSelector.value = first.model || defaultModel;
  if (!modelSelector.value) modelSelector.value = defaultModel;
  history = loaded;
}

async function startStudio(name) {
  element("identity").textContent = name;
  await loadTopics();
  const options = await api("/models");
  defaultModel = options.default;
  modelSelector.replaceChildren();
  const labels = {bailian: "百炼", deepseek: "DeepSeek", rag: "知识库", tools: "工具模式"};
  for (const key of options.model_options) modelSelector.append(new Option(labels[key] || key, key));
  modelSelector.hidden = options.model_options.length === 0;
  modelSelector.value = defaultModel;
  media = await api("/media");
  clearImageSelection();
  element("image-tool").hidden = !media.image;
  auth.hidden = true;
  studio.hidden = false;
  question.value = "";
  render();
  question.focus();
}

element("mode").onclick = () => {
  creating = !creating;
  element("auth-title").textContent = creating ? "创建账号" : "登录研习室";
  element("account-submit").textContent = creating ? "注册并登录" : "登录";
  element("mode").textContent = creating ? "已有账号，返回登录" : "创建账号";
  element("account-form").elements.password.autocomplete = creating ? "new-password" : "current-password";
  element("auth-status").textContent = "";
};

element("account-form").onsubmit = async (event) => {
  event.preventDefault();
  const form = new FormData(event.target);
  const data = {username: form.get("username"), password: form.get("password")};
  const submit = element("account-submit");
  submit.disabled = true;
  element("auth-status").textContent = "";
  try {
    if (creating) await api("/register", data);
    await api("/login", data);
    event.target.reset();
    await startStudio(data.username);
  } catch (error) {
    element("auth-status").textContent = error.message;
  } finally {
    submit.disabled = false;
  }
};

element("new").onclick = () => work(async () => {
  selected = null;
  history = [];
  modelSelector.value = defaultModel;
  question.value = "";
  question.focus();
});
element("more").onclick = () => work(() => loadTopics(nextTopic));
element("logout").onclick = () => work(async () => {
  await api("/logout", {});
  showLogin();
});
document.querySelectorAll(".suggestions button").forEach((button) => {
  button.onclick = () => { question.value = button.textContent; question.focus(); };
});

async function speak(text) {
  const created = await api("/tts", {text});
  const deadline = Date.now() + 60000;
  element("chat-status").textContent = "正在合成语音…";
  while (Date.now() < deadline) {
    const task = await api("/tts/" + encodeURIComponent(created.task_id));
    if (task.status === "failed") throw new Error("语音合成失败。");
    if (task.status === "done") {
      const player = element("playback");
      player.src = task.speech_url;
      player.hidden = false;
      return;
    }
    await new Promise((resolve) => setTimeout(resolve, 1000));
  }
  throw new Error("语音任务仍在处理中。");
}

function clearImageSelection() {
  const previous = imageUpload;
  imageUpload = null;
  previous?.controller?.abort();
  if (previous?.previewUrl) URL.revokeObjectURL(previous.previewUrl);
  const preview = element("image-preview");
  preview.removeAttribute("src");
  preview.hidden = true;
  element("image-file").value = "";
  element("image-card").hidden = true;
  element("image-choose").textContent = "选择图片分类";
  element("image-clear").textContent = "清除";
  element("image-retry").hidden = true;
  element("image-result").hidden = true;
}

function imageStatus(text, state) {
  const status = element("image-status");
  status.dataset.state = state;
  status.textContent = text;
}

function readImage(file, signal) {
  return new Promise((resolve, reject) => {
    const reader = new FileReader();
    const abort = () => reader.abort();
    signal.addEventListener("abort", abort, {once: true});
    reader.onloadend = () => signal.removeEventListener("abort", abort);
    reader.onload = () => resolve(reader.result.split(",", 2)[1]);
    reader.onerror = () => reject(new Error("无法读取图片，请重新选择。"));
    reader.onabort = () => reject(new DOMException("Image read aborted", "AbortError"));
    reader.readAsDataURL(file);
  });
}

function showImageResult(result) {
  if (typeof result.label !== "string" || !Number.isFinite(result.confidence) ||
      result.confidence < 0 || result.confidence > 1) {
    throw new Error("无法读取分类结果，请重试。");
  }
  const label = result.label.replace(/^n\d+\s+/, "").trim();
  if (!label) throw new Error("模型没有返回可显示的类别，请重试。");
  element("image-class").textContent = label;
  element("image-confidence").textContent = "置信度 " + Math.round(result.confidence * 100) + "%";
  element("image-tip").hidden = result.confidence >= 0.5;
  element("image-result").hidden = false;
  imageStatus("识别完成", "done");
}

async function classifyImage(upload) {
  if (imageUpload !== upload || upload.controller) return;
  const controller = new AbortController();
  upload.controller = controller;
  const timeout = setTimeout(() => controller.abort(), 15000);
  element("image-retry").hidden = true;
  element("image-result").hidden = true;
  element("image-clear").textContent = "取消";
  imageStatus("正在读取图片…", "pending");
  try {
    const base64 = await readImage(upload.file, controller.signal);
    if (imageUpload !== upload) return;
    imageStatus("正在上传并识别…", "pending");
    const result = await api("/classify", {base64}, controller.signal);
    if (imageUpload === upload) showImageResult(result);
  } catch (error) {
    if (imageUpload !== upload) return;
    if (error.status === 401) {
      showLogin();
      element("auth-status").textContent = "登录已过期，请登录后重新上传。";
      return;
    }
    let detail = error.message;
    if (controller.signal.aborted) detail = "识别超时，请重试。";
    else if (error.status === 400) detail = "图片无法识别，请换一张尺寸合适的 JPG 或 PNG。";
    else if (error.status === 413) detail = "图片大小上限为 750 KB。";
    else if (error.status === 429) detail = "请求太频繁，请稍后重试。";
    else if (error.status >= 500) detail = "识别服务暂时不可用，请稍后重试。";
    else if (error instanceof TypeError) detail = "连接中断，请检查网络后重试。";
    imageStatus(detail, "error");
    element("image-retry").hidden = error.status === 400 || error.status === 413;
  } finally {
    clearTimeout(timeout);
    if (imageUpload === upload) {
      upload.controller = null;
      element("image-clear").textContent = "清除";
    }
  }
}

element("image-choose").onclick = () => element("image-file").click();
element("image-clear").onclick = clearImageSelection;
element("image-retry").onclick = () => {
  if (imageUpload) classifyImage(imageUpload);
};
element("image-file").onchange = (event) => {
  const file = event.target.files[0];
  if (!file) return;

  clearImageSelection();
  element("image-card").hidden = false;
  element("image-name").textContent = file.name;
  element("image-choose").textContent = "换一张";
  const isImage = file.type ? ["image/jpeg", "image/png"].includes(file.type) : /\.(jpe?g|png)$/i.test(file.name);
  if (!isImage || file.size === 0 || file.size > 750000) {
    imageStatus("请选择 750 KB 以内的 JPG 或 PNG 图片。", "error");
    return;
  }

  const preview = element("image-preview");
  const previewUrl = URL.createObjectURL(file);
  imageUpload = {file, previewUrl, controller: null};
  preview.src = previewUrl;
  preview.hidden = false;
  classifyImage(imageUpload);
};

async function streamedReply(id, body) {
  const base = "/conversations/" + encodeURIComponent(id);
  if (!window.ReadableStream) return api(base + "/reply", body);
  const result = await fetch("/api" + base + "/stream", {
    method: "POST",
    headers: {"Content-Type": "application/json", Accept: "text/event-stream"},
    body: JSON.stringify(body)
  });
  if (!result.ok) {
    const payload = await result.json().catch(() => ({}));
    const error = new Error(payload.error || "请求失败（" + result.status + "）");
    error.status = result.status;
    throw error;
  }
  const preview = element("stream-preview");
  const paragraph = preview.querySelector("p");
  paragraph.textContent = "";
  const reader = result.body.getReader();
  const decoder = new TextDecoder();
  let buffered = "";
  let completed;
  try {
    while (true) {
      const {done, value} = await reader.read();
      if (done) break;
      buffered += decoder.decode(value, {stream: true});
      let end;
      while ((end = buffered.indexOf("\n\n")) !== -1) {
        const event = buffered.slice(0, end).split("\n");
        buffered = buffered.slice(end + 2);
        const kind = event[0].slice(7);
        const payload = JSON.parse(event[1].slice(6));
        if (kind === "delta") {
          preview.hidden = false;
          paragraph.append(document.createTextNode(payload.text));
          const region = element("scroll-area");
          region.scrollTop = region.scrollHeight;
        } else if (kind === "done") {
          completed = payload;
        } else if (kind === "error") {
          const error = new Error(payload.error || "生成回复失败。");
          error.status = payload.status;
          throw error;
        }
      }
      if (completed) return completed;
    }
    throw new Error("回复连接提前中断。");
  } finally {
    preview.hidden = true;
    await reader.cancel().catch(() => {});
  }
}

async function generateReply(id, input, model) {
  const body = {...(input && {question: input}), ...(model && {model})};
  const sequence = history.at(-1)?.seq_no ?? 0;
  const status = element("chat-status");
  status.textContent = "正在生成回复…";
  render(input, true);

  let result;
  try {
    result = await streamedReply(id, body);
  } catch (error) {
    // A lost connection can hide a reply the server already committed.
    await openTopic(id).catch((historyError) => { throw chatFailure(historyError); });
    const last = history.at(-1);
    const expected = sequence + (input ? 2 : 1);
    if (last?.role === "assistant" && last.seq_no === expected &&
        (!input || history.at(-2)?.content === input)) return;
    if (last?.seq_no !== sequence) {
      throw new Error("对话已经更新，请确认历史后再发送。");
    }
    if (!window.ReadableStream || (error.status && error.status !== 502)) throw chatFailure(error);

    status.textContent = "回复连接中断，正在自动恢复…";
    try {
      result = await api("/conversations/" + encodeURIComponent(id) + "/reply", body);
    } catch (fallbackError) {
      throw chatFailure(fallbackError);
    }
  }

  if (input) history.push({seq_no: sequence + 1, role: "user", content: input});
  history.push({seq_no: sequence + (input ? 2 : 1), role: "assistant", content: result.answer});
  render();
  // "done" and the JSON reply both arrive after commit. Keep the visible reply if history is unavailable.
  await openTopic(id).catch(() => {});
}

function chatFailure(error) {
  const messages = {
    409: "对话已更新，请确认历史后再发送。",
    429: "发送太频繁，请稍等片刻再试。",
    503: "模型服务暂时不可用，请稍后再试。",
    504: "模型回复超时，请稍后再试。"
  };
  if (error.status !== 401) {
    error.message = messages[error.status] || "回复未能完成，可以重试或继续提问。";
  }
  return error;
}

element("ask").onsubmit = (event) => {
  event.preventDefault();
  const draft = question.value;
  const input = draft.trim();
  if (!input) return;
  work(async () => {
    const model = modelSelector.value;
    let nextQuestion = input;
    if (!selected) {
      const title = Array.from(input).slice(0, 45).join("");
      const created = await api("/conversations", {title, question: input, ...(model && {model})});
      selected = {conversation_id: created.conversation_id, title};
      topics.unshift(selected);
      history = [{seq_no: 1, role: "user", content: input}];
      if (question.value === draft) question.value = "";
      nextQuestion = "";
    }
    await generateReply(selected.conversation_id, nextQuestion, model);
    if (question.value === draft) question.value = "";
  });
};

(async () => {
  try { await startStudio((await api("/me")).username); }
  catch (error) {
    showLogin();
    if (error.status !== 401) element("auth-status").textContent = error.message;
  }
})();

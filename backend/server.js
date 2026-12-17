import express from "express";
import multer from "multer";
import OpenAI, { toFile } from "openai";

const app = express();
const upload = multer({ storage: multer.memoryStorage(), limits: { fileSize: 8 * 1024 * 1024 } });
const port = process.env.PORT || 3000;
const apiKey = process.env.OPENAI_API_KEY;
if (!apiKey) console.warn("OPENAI_API_KEY is not set; /voice will return 503.");
const ai = apiKey ? new OpenAI({ apiKey }) : null;

app.get("/health", (_req, res) => res.json({ ok: true, service: "NOVA AI backend" }));
app.post("/voice", upload.single("audio"), async (req, res) => {
  if (!ai) return res.status(503).json({ error: "Backend owner must configure OPENAI_API_KEY." });
  if (!req.file) return res.status(400).json({ error: "Missing audio field." });
  try {
    const transcript = await ai.audio.transcriptions.create({
      file: await toFile(req.file.buffer, "voice.wav", { type: "audio/wav" }),
      model: "gpt-4o-mini-transcribe"
    });
    const answer = await ai.chat.completions.create({
      model: "gpt-4o-mini",
      temperature: 0.5,
      messages: [
        { role: "system", content: "You are NOVA, a concise, friendly Hindi-English voice assistant. Reply naturally in the language the speaker used. Keep spoken answers brief. If the user asks to open an app or search on their phone, explain that phone actions require the NOVA Android companion; do not claim an action was completed." },
        { role: "user", content: transcript.text || "I could not understand the audio. Ask me to repeat." }
      ]
    });
    const text = answer.choices?.[0]?.message?.content?.trim() || "Sorry, please say that again.";
    const speech = await ai.audio.speech.create({
      model: "gpt-4o-mini-tts",
      voice: "alloy",
      input: text,
      response_format: "wav"
    });
    res.setHeader("Content-Type", "audio/wav");
    res.setHeader("X-NOVA-Transcript", encodeURIComponent(transcript.text || ""));
    res.setHeader("X-NOVA-Reply", encodeURIComponent(text));
    res.send(Buffer.from(await speech.arrayBuffer()));
  } catch (err) {
    console.error("NOVA voice request failed:", err?.message || err);
    res.status(502).json({ error: "AI request failed. Check backend logs and API billing/model access." });
  }
});
app.listen(port, "0.0.0.0", () => console.log(`NOVA backend listening on ${port}`));

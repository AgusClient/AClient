// AClient Voice-to-Text Relay - Cloudflare Worker (Groq Whisper whisper-large-v3-turbo)
// Configura el Secret: GROQ_API_KEY en Settings -> Variables and Secrets (o `wrangler secret put GROQ_API_KEY`)
// Variables opcionales: GROQ_MODEL (default: whisper-large-v3-turbo), RATE_LIMIT_PER_MIN (default: 15)

const GROQ_TRANSCRIBE_URL = 'https://api.groq.com/openai/v1/audio/transcriptions';
const MAX_WAV_BYTES = 524288; // 512 KB (~16s a 16 kHz mono 16-bit)
const MIN_WAV_BYTES = 1024;
const RATE_WINDOW_MS = 60000;

const ipBuckets = new Map();

function checkRateLimit(ip, limitPerMin) {
  const now = Date.now();
  if (ipBuckets.size > 2048) {
    for (const [k, b] of ipBuckets.entries()) {
      if (now - b.start >= RATE_WINDOW_MS) {
        ipBuckets.delete(k);
      }
    }
  }
  let bucket = ipBuckets.get(ip);
  if (!bucket || now - bucket.start >= RATE_WINDOW_MS) {
    bucket = { start: now, count: 0 };
  }
  bucket.count += 1;
  ipBuckets.set(ip, bucket);
  return bucket.count <= limitPerMin;
}

function isValidWavHeader(buf) {
  if (!buf || buf.byteLength < 44) return false;
  const view = new Uint8Array(buf, 0, 12);
  // "RIFF" ... "WAVE"
  return (
    view[0] === 0x52 && view[1] === 0x49 && view[2] === 0x46 && view[3] === 0x46 &&
    view[8] === 0x57 && view[9] === 0x41 && view[10] === 0x56 && view[11] === 0x45
  );
}

function cleanTranscript(rawText) {
  if (!rawText || typeof rawText !== 'string') return '';
  let text = rawText.replace(/[\r\n\t]+/g, ' ').replace(/\s{2,}/g, ' ').trim();
  if (!text) return '';

  const lower = text.toLowerCase().replace(/[.!,?¡¿]/g, '').trim();
  const hallucinations = new Set([
    'gracias por ver el video',
    'gracias por ver este video',
    'subtitulos realizados por la comunidad de amaraorg',
    'subtítulos realizados por la comunidad de amaraorg',
    'subtitulos por la comunidad de amaraorg',
    'subtítulos por la comunidad de amaraorg',
    'subtitulado por',
    'thank you for watching',
    'thanks for watching',
    'you',
  ]);
  if (!lower || hallucinations.has(lower)) return '';

  if (text.length > 255) {
    text = text.slice(0, 255).trim();
  }
  return text;
}

export default {
  async fetch(request, env) {
    const url = new URL(request.url);
    const corsHeaders = {
      'Access-Control-Allow-Origin': '*',
      'Access-Control-Allow-Methods': 'GET, POST, OPTIONS',
      'Access-Control-Allow-Headers': 'Content-Type, User-Agent, X-AClient-Lang, X-AClient-Version',
    };
    const jsonHeaders = {
      'Content-Type': 'application/json; charset=utf-8',
      ...corsHeaders,
    };

    if (request.method === 'OPTIONS') {
      return new Response(null, { status: 204, headers: corsHeaders });
    }

    if (url.pathname === '/health' && request.method === 'GET') {
      return new Response(JSON.stringify({ ok: true, service: 'aclient-voice-text' }), { status: 200, headers: jsonHeaders });
    }

    if (request.method !== 'POST' || (url.pathname !== '/api/transcribe' && url.pathname !== '/')) {
      return new Response(JSON.stringify({ error: 'Ruta o metodo no soportado' }), { status: 404, headers: jsonHeaders });
    }

    if (!env.GROQ_API_KEY) {
      return new Response(JSON.stringify({ error: 'GROQ_API_KEY no configurada en el Worker' }), { status: 500, headers: jsonHeaders });
    }

    const clientIp = request.headers.get('CF-Connecting-IP') || 'unknown';
    const limitPerMin = Math.max(1, Number(env.RATE_LIMIT_PER_MIN || 15));
    if (!checkRateLimit(clientIp, limitPerMin)) {
      return new Response(JSON.stringify({ error: 'Demasiadas solicitudes, espera unos segundos' }), { status: 429, headers: jsonHeaders });
    }

    const audioBuf = await request.arrayBuffer();
    if (audioBuf.byteLength < MIN_WAV_BYTES || audioBuf.byteLength > MAX_WAV_BYTES) {
      return new Response(JSON.stringify({ error: 'Tamano de audio invalido (min 1KB, max 512KB)' }), { status: 400, headers: jsonHeaders });
    }

    if (!isValidWavHeader(audioBuf)) {
      return new Response(JSON.stringify({ error: 'Formato WAV invalido' }), { status: 400, headers: jsonHeaders });
    }

    const rawLang = (request.headers.get('X-AClient-Lang') || '').trim().toLowerCase();
    const langCode = (rawLang !== 'auto' && /^[a-z]{2}$/.test(rawLang)) ? rawLang : '';

    const formData = new FormData();
    formData.append('file', new Blob([audioBuf], { type: 'audio/wav' }), 'audio.wav');
    formData.append('model', env.GROQ_MODEL || 'whisper-large-v3-turbo');
    formData.append('response_format', 'json');
    formData.append('temperature', '0');
    formData.append('prompt', 'DDNet, Gores, hook, freeze, dummy, hammer, solo, team, skip, fail, save');
    if (langCode) {
      formData.append('language', langCode);
    }

    try {
      const groqRes = await fetch(GROQ_TRANSCRIBE_URL, {
        method: 'POST',
        headers: {
          Authorization: `Bearer ${env.GROQ_API_KEY}`,
        },
        body: formData,
      });

      const groqText = await groqRes.text();
      let groqData = null;
      try {
        groqData = JSON.parse(groqText);
      } catch (_) {}

      if (!groqRes.ok) {
        const errMsg = (groqData && groqData.error && (groqData.error.message || groqData.error)) || `Error Groq HTTP ${groqRes.status}`;
        return new Response(JSON.stringify({ error: String(errMsg) }), { status: groqRes.status >= 400 ? groqRes.status : 502, headers: jsonHeaders });
      }

      const cleanText = cleanTranscript(groqData ? groqData.text : '');
      return new Response(JSON.stringify({ text: cleanText }), { status: 200, headers: jsonHeaders });
    } catch (err) {
      return new Response(JSON.stringify({ error: err && err.message ? err.message : 'Error conectando con Groq' }), { status: 502, headers: jsonHeaders });
    }
  },
};

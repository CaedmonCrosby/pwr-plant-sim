// Cloudflare Worker + Durable Objects:
// Global Public Server Browser + 6-character Room Codes + Binary WebSocket-to-UDP Relay
// for PWR Plant Simulator (Windows & macOS cross-play, zero port forwarding required).

const CODE_ALPHABET = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"; // no 0/O/1/I ambiguity
const ROOM_TTL_MS = 45_000; // expire rooms after 45s without heartbeat

function corsHeaders() {
  return {
    "Access-Control-Allow-Origin": "*",
    "Access-Control-Allow-Methods": "GET,POST,DELETE,OPTIONS",
    "Access-Control-Allow-Headers": "Content-Type,Authorization",
  };
}

function jsonResp(data, status = 200) {
  return new Response(JSON.stringify(data), {
    status,
    headers: { "Content-Type": "application/json", ...corsHeaders() },
  });
}

function randomCode(len = 6) {
  const bytes = new Uint8Array(len);
  crypto.getRandomValues(bytes);
  let out = "";
  for (let i = 0; i < len; i++) out += CODE_ALPHABET[bytes[i] % CODE_ALPHABET.length];
  return out;
}

function randomToken() {
  const bytes = new Uint8Array(18);
  crypto.getRandomValues(bytes);
  return [...bytes].map((b) => b.toString(16).padStart(2, "0")).join("");
}

function cleanStr(v, maxLen = 40) {
  if (typeof v !== "string") return "";
  return v.replace(/[\r\n\t|]/g, " ").trim().slice(0, maxLen);
}

export default {
  async fetch(request, env) {
    if (request.method === "OPTIONS") {
      return new Response(null, { status: 204, headers: corsHeaders() });
    }

    const url = new URL(request.url);
    const path = url.pathname;

    if (path === "/" || path === "/health") {
      return jsonResp({ ok: true, service: "pwr-sim-relay", version: 1 });
    }

    // Lobby directory routes -> single global LobbyDO
    if (path === "/api/rooms" || path.startsWith("/api/rooms/")) {
      const id = env.LOBBY.idFromName("global-lobby-v1");
      const stub = env.LOBBY.get(id);
      return stub.fetch(request);
    }

    // Binary WebSocket relay routes -> per-room RoomRelayDO
    if (path.startsWith("/relay/")) {
      const rawCode = path.slice("/relay/".length).split("/")[0].toUpperCase().replace(/[^A-Z0-9]/g, "");
      if (rawCode.length < 4 || rawCode.length > 10) {
        return jsonResp({ error: "invalid room code" }, 400);
      }
      const id = env.ROOM.idFromName(rawCode);
      const stub = env.ROOM.get(id);
      return stub.fetch(request);
    }

    return jsonResp({ error: "not found" }, 404);
  },
};

export class LobbyDO {
  constructor(state) {
    this.state = state;
    this.rooms = new Map();
  }

  prune() {
    const now = Date.now();
    for (const [code, room] of this.rooms.entries()) {
      if (now - room.updatedAt > ROOM_TTL_MS) {
        this.rooms.delete(code);
      }
    }
  }

  async fetch(request) {
    this.prune();
    const url = new URL(request.url);
    const path = url.pathname;

    // GET /api/rooms -> list all active public rooms
    if (request.method === "GET" && path === "/api/rooms") {
      const list = [];
      for (const room of this.rooms.values()) {
        if (!room.isPublic) continue;
        list.push({
          code: room.code,
          name: room.name,
          host: room.host,
          players: room.players,
          maxPlayers: room.maxPlayers,
          timeWeather: room.timeWeather,
          platform: room.platform,
          version: room.version,
        });
      }
      list.sort((a, b) => b.players - a.players);
      return jsonResp({ rooms: list, count: list.length });
    }

    // GET /api/rooms/:code -> check if a room code exists (public OR private)
    if (request.method === "GET" && path.startsWith("/api/rooms/")) {
      const code = path.slice("/api/rooms/".length).toUpperCase().replace(/[^A-Z0-9]/g, "");
      const room = this.rooms.get(code);
      if (!room) return jsonResp({ found: false, error: "room not found" }, 404);
      return jsonResp({
        found: true,
        code: room.code,
        name: room.name,
        host: room.host,
        players: room.players,
        maxPlayers: room.maxPlayers,
        timeWeather: room.timeWeather,
        platform: room.platform,
      });
    }

    // POST /api/rooms -> create or heartbeat a room
    if (request.method === "POST" && path === "/api/rooms") {
      let body = {};
      try {
        body = await request.json();
      } catch {
        return jsonResp({ error: "invalid json" }, 400);
      }

      const reqCode = cleanStr(body.code || "", 10).toUpperCase().replace(/[^A-Z0-9]/g, "");
      const reqToken = cleanStr(body.token || "", 64);

      let room = reqCode ? this.rooms.get(reqCode) : null;
      if (room && room.token === reqToken) {
        // Heartbeat update
        room.name = cleanStr(body.name || room.name, 36) || "San Onofre Shift";
        room.host = cleanStr(body.host || room.host, 24) || "Operator";
        room.players = Math.max(1, Math.min(32, Number(body.players) || 1));
        room.maxPlayers = Math.max(2, Math.min(32, Number(body.maxPlayers) || 16));
        room.timeWeather = cleanStr(body.timeWeather || room.timeWeather, 28);
        room.isPublic = body.isPublic !== false;
        room.platform = cleanStr(body.platform || room.platform, 16) || "Win64";
        room.version = cleanStr(body.version || room.version, 16) || "1";
        room.updatedAt = Date.now();
      } else {
        // New room
        let code = randomCode(6);
        while (this.rooms.has(code)) code = randomCode(6);
        room = {
          code,
          token: randomToken(),
          name: cleanStr(body.name || "San Onofre Shift", 36) || "San Onofre Shift",
          host: cleanStr(body.host || "Operator", 24) || "Operator",
          players: Math.max(1, Math.min(32, Number(body.players) || 1)),
          maxPlayers: Math.max(2, Math.min(32, Number(body.maxPlayers) || 16)),
          timeWeather: cleanStr(body.timeWeather || "12:00 Clear", 28),
          isPublic: body.isPublic !== false,
          platform: cleanStr(body.platform || "Win64", 16) || "Win64",
          version: cleanStr(body.version || "1", 16) || "1",
          updatedAt: Date.now(),
        };
        this.rooms.set(code, room);
      }

      return jsonResp({
        ok: true,
        code: room.code,
        token: room.token,
      });
    }

    // DELETE /api/rooms/:code -> close room
    if (request.method === "DELETE" && path.startsWith("/api/rooms/")) {
      const code = path.slice("/api/rooms/".length).toUpperCase().replace(/[^A-Z0-9]/g, "");
      const token = url.searchParams.get("token") || "";
      const room = this.rooms.get(code);
      if (room && (!room.token || room.token === token)) {
        this.rooms.delete(code);
      }
      return jsonResp({ ok: true });
    }

    return jsonResp({ error: "not found" }, 404);
  }
}

export class RoomRelayDO {
  constructor(state) {
    this.state = state;
    this.hostWs = null;
    this.hostToken = "";
    this.clients = new Map(); // clientId (uint16) -> WebSocket
    this.nextClientId = 1;
  }

  allocClientId() {
    for (let tries = 0; tries < 65000; tries++) {
      const id = this.nextClientId;
      this.nextClientId = this.nextClientId >= 65000 ? 1 : this.nextClientId + 1;
      if (!this.clients.has(id)) return id;
    }
    return 0;
  }

  async fetch(request) {
    if (request.headers.get("Upgrade") !== "websocket") {
      return jsonResp({
        ok: true,
        hostConnected: this.hostWs !== null,
        clientCount: this.clients.size,
      });
    }

    const url = new URL(request.url);
    const role = (url.searchParams.get("role") || "client").toLowerCase();
    const token = url.searchParams.get("token") || "";

    const pair = new WebSocketPair();
    const [clientSide, serverSide] = Object.values(pair);
    serverSide.accept();

    if (role === "host") {
      if (this.hostWs) {
        try {
          this.hostWs.close(1000, "replaced by new host connection");
        } catch {}
      }
      this.hostWs = serverSide;
      this.hostToken = token;

      serverSide.addEventListener("message", (evt) => {
        if (typeof evt.data === "string") return; // keepalive ping
        const buf = new Uint8Array(evt.data);
        if (buf.byteLength < 3) return;
        // First 2 bytes = little-endian uint16 clientId; remainder = raw UE UDP payload
        const clientId = buf[0] | (buf[1] << 8);
        const target = this.clients.get(clientId);
        if (target) {
          try {
            target.send(buf.subarray(2));
          } catch {
            this.clients.delete(clientId);
          }
        }
      });

      const cleanupHost = () => {
        if (this.hostWs === serverSide) {
          this.hostWs = null;
          for (const ws of this.clients.values()) {
            try {
              ws.close(1001, "host disconnected");
            } catch {}
          }
          this.clients.clear();
        }
      };
      serverSide.addEventListener("close", cleanupHost);
      serverSide.addEventListener("error", cleanupHost);
    } else {
      if (!this.hostWs) {
        try {
          serverSide.close(1013, "host offline");
        } catch {}
        return new Response(null, { status: 101, webSocket: clientSide });
      }

      const clientId = this.allocClientId();
      if (!clientId) {
        try {
          serverSide.close(1013, "room full");
        } catch {}
        return new Response(null, { status: 101, webSocket: clientSide });
      }

      this.clients.set(clientId, serverSide);

      serverSide.addEventListener("message", (evt) => {
        if (typeof evt.data === "string") return; // keepalive ping
        if (!this.hostWs) return;
        const payload = new Uint8Array(evt.data);
        if (payload.byteLength === 0 || payload.byteLength > 2048) return;
        const framed = new Uint8Array(2 + payload.byteLength);
        framed[0] = clientId & 0xff;
        framed[1] = (clientId >> 8) & 0xff;
        framed.set(payload, 2);
        try {
          this.hostWs.send(framed);
        } catch {}
      });

      const cleanupClient = () => {
        this.clients.delete(clientId);
        // Notify host with a 2-byte zero-payload control frame so it can close that client's local UDP socket
        if (this.hostWs) {
          const dropFrame = new Uint8Array(2);
          dropFrame[0] = clientId & 0xff;
          dropFrame[1] = (clientId >> 8) & 0xff;
          try {
            this.hostWs.send(dropFrame);
          } catch {}
        }
      };
      serverSide.addEventListener("close", cleanupClient);
      serverSide.addEventListener("error", cleanupClient);
    }

    return new Response(null, { status: 101, webSocket: clientSide });
  }
}

"""Convert a 3D Builds --built JSON into one binary STL per body, in the assembly's axes plus an offset.
usage: python3 built2stl.py built.json OUTDIR [dx dy dz]"""
import json, base64, struct, sys, os
import numpy as np
src, out = sys.argv[1], sys.argv[2]
off = np.array([float(v) for v in sys.argv[3:6]]) if len(sys.argv) > 5 else np.zeros(3)
j = json.load(open(src)); os.makedirs(out, exist_ok=True)
for b in j["bodies"]:
    s = j["shapes"][b["shape"]]
    P = np.frombuffer(base64.b64decode(s["positions"]), dtype="<f4").reshape(-1, 3).astype(np.float64)
    I = np.frombuffer(base64.b64decode(s["indices"]), dtype="<u4").reshape(-1, 3)
    M = np.array(b["matrix"], dtype=np.float64).reshape(4, 4)
    # three.js style column-major: try both and keep the one whose last row is 0 0 0 1
    if abs(M[3, 3] - 1) < 1e-9 and np.allclose(M[3, :3], 0): R, T = M[:3, :3], M[:3, 3]
    else: R, T = M.T[:3, :3], M.T[:3, 3]
    W = P @ R.T + T + off
    name = b["id"].split("#")[-1]
    tri = W[I]
    n = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0]); n /= (np.linalg.norm(n, axis=1, keepdims=True) + 1e-12)
    with open(os.path.join(out, f"{name}.stl"), "wb") as f:
        f.write(b"\0" * 80 + struct.pack("<I", len(I)))
        rec = np.zeros(len(I), dtype=[("n", "<f4", 3), ("v", "<f4", (3, 3)), ("a", "<u2")])
        rec["n"] = n; rec["v"] = tri; f.write(rec.tobytes())
    lo, hi = W.min(0), W.max(0)
    print(f"{name:12s} {b.get('color',''):8s} tris {len(I):6d}  x {lo[0]:7.1f}..{hi[0]:7.1f}  y {lo[1]:7.1f}..{hi[1]:7.1f}  z {lo[2]:6.1f}..{hi[2]:6.1f}")
for jn in j.get("joints", []): print("joint", jn["name"], jn.get("axis"), jn.get("limits"))

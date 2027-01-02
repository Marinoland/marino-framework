/* Tilemaps and navmesh. world-model.js imports this for a graphics-tilemap build. */
import { tilemapSim } from "./sim-hooks.js";

function tileCoord(columns, rows, column, row) {
  if (!Number.isInteger(column) || !Number.isInteger(row) ||
      column < 0 || row < 0 || column >= columns || row >= rows) {
    throw new Error("Tile coordinate is outside the map.");
  }
  return row * columns + column;
}

function tileSprites(component) {
  const cell = component.cell;
  const columns = component.columns;
  const rows = component.rows;
  const data = component.data || [];
  const draws = [];
  for (let row = 0; row < rows; row += 1) {
    for (let column = 0; column < columns; column += 1) {
      const tile = data[row * columns + column] || 0;
      if (tile === 0) continue;
      draws.push({
        column,
        row,
        tile,
        x: column * cell,
        y: row * cell,
        width: cell,
        height: cell,
      });
    }
  }
  return draws;
}

function tileBoxes(component, solidIds) {
  const cell = component.cell;
  const columns = component.columns;
  const rows = component.rows;
  const data = component.data || [];
  const boxes = [];
  const solid = solidIds instanceof Set ? solidIds : new Set(solidIds || []);
  for (let row = 0; row < rows; row += 1) {
    let start = -1;
    for (let column = 0; column <= columns; column += 1) {
      const tile = column < columns ? (data[row * columns + column] || 0) : 0;
      const blocked = solid.has(tile);
      if (blocked && start < 0) start = column;
      if ((!blocked || column === columns) && start >= 0) {
        const span = column - start;
        boxes.push({
          id: `~tile:${row}:${start}`,
          motion: "static",
          shape: "box",
          x: (start + span / 2) * cell,
          y: (row + 0.5) * cell,
          width: span * cell,
          height: cell,
          radius: 0,
          rotation: 0,
          vx: 0,
          vy: 0,
          av: 0,
          fx: 0,
          fy: 0,
          torque: 0,
          mass: 0,
          gravityScale: 0,
          freezeRotation: true,
          layer: 0,
          trigger: false,
          friction: 0.2,
          bounce: 0,
          space: "world",
        });
        start = -1;
      }
    }
  }
  return boxes;
}

function gridPath(columns, rows, blocked, fromColumn, fromRow, toColumn, toRow) {
  function inside(column, row) {
    return column >= 0 && row >= 0 && column < columns && row < rows;
  }
  function key(column, row) {
    return `${column},${row}`;
  }
  function solid(column, row) {
    return blocked.has(key(column, row));
  }
  if (!inside(fromColumn, fromRow) || !inside(toColumn, toRow)) return null;
  if (solid(fromColumn, fromRow) || solid(toColumn, toRow)) return null;
  const goal = key(toColumn, toRow);
  const open = [{ c: fromColumn, r: fromRow, g: 0, f: 0 }];
  const came = new Map();
  const cost = new Map([[key(fromColumn, fromRow), 0]]);
  const seen = new Set();
  let expanded = 0;
  const budget = columns * rows;
  const dirs = [
    [1, 0, 1], [-1, 0, 1], [0, 1, 1], [0, -1, 1],
    [1, 1, 1.414], [1, -1, 1.414], [-1, 1, 1.414], [-1, -1, 1.414],
  ];
  while (open.length > 0) {
    open.sort((left, right) => left.f - right.f);
    const current = open.shift();
    const id = key(current.c, current.r);
    if (seen.has(id)) continue;
    seen.add(id);
    expanded += 1;
    if (expanded > budget) return null;
    if (id === goal) {
      const path = [];
      let walk = id;
      while (walk !== undefined) {
        const parts = walk.split(",");
        path.push({ column: Number(parts[0]), row: Number(parts[1]) });
        walk = came.get(walk);
      }
      path.reverse();
      return path;
    }
    for (const dir of dirs) {
      const column = current.c + dir[0];
      const row = current.r + dir[1];
      if (!inside(column, row) || solid(column, row)) continue;
      if (dir[0] !== 0 && dir[1] !== 0) {
        if (solid(current.c + dir[0], current.r) || solid(current.c, current.r + dir[1])) continue;
      }
      const next = key(column, row);
      const g = current.g + dir[2];
      const known = cost.get(next);
      if (known !== undefined && g >= known - 1e-9) continue;
      cost.set(next, g);
      came.set(next, id);
      open.push({ c: column, r: row, g, f: g + Math.hypot(toColumn - column, toRow - row) });
    }
  }
  return null;
}

function pointInTriangle(px, pz, triangle) {
  const ax = triangle[0].x;
  const az = triangle[0].z;
  const bx = triangle[1].x;
  const bz = triangle[1].z;
  const cx = triangle[2].x;
  const cz = triangle[2].z;
  const v0x = cx - ax;
  const v0z = cz - az;
  const v1x = bx - ax;
  const v1z = bz - az;
  const v2x = px - ax;
  const v2z = pz - az;
  const dot00 = v0x * v0x + v0z * v0z;
  const dot01 = v0x * v1x + v0z * v1z;
  const dot02 = v0x * v2x + v0z * v2z;
  const dot11 = v1x * v1x + v1z * v1z;
  const dot12 = v1x * v2x + v1z * v2z;
  const denom = dot00 * dot11 - dot01 * dot01;
  if (Math.abs(denom) < 1e-12) return false;
  const u = (dot11 * dot02 - dot01 * dot12) / denom;
  const v = (dot00 * dot12 - dot01 * dot02) / denom;
  return u >= -1e-6 && v >= -1e-6 && u + v <= 1 + 1e-6;
}

function triangleHeight(px, pz, triangle) {
  const ax = triangle[0].x;
  const az = triangle[0].z;
  const bx = triangle[1].x;
  const bz = triangle[1].z;
  const cx = triangle[2].x;
  const cz = triangle[2].z;
  const v0x = cx - ax;
  const v0z = cz - az;
  const v1x = bx - ax;
  const v1z = bz - az;
  const v2x = px - ax;
  const v2z = pz - az;
  const dot00 = v0x * v0x + v0z * v0z;
  const dot01 = v0x * v1x + v0z * v1z;
  const dot02 = v0x * v2x + v0z * v2z;
  const dot11 = v1x * v1x + v1z * v1z;
  const dot12 = v1x * v2x + v1z * v2z;
  const denom = dot00 * dot11 - dot01 * dot01;
  const u = (dot11 * dot02 - dot01 * dot12) / denom;
  const v = (dot00 * dot12 - dot01 * dot02) / denom;
  const w = 1 - u - v;
  return triangle[0].y * w + triangle[1].y * v + triangle[2].y * u;
}

function bakeNav(triangles, settings) {
  const cell = settings.cell > 0 ? settings.cell : 0.3;
  const radius = settings.radius > 0 ? settings.radius : 0;
  const slope = settings.slope === undefined ? 45 : settings.slope;
  const minNormal = Math.cos(slope * Math.PI / 180);
  let minX = Infinity;
  let minZ = Infinity;
  let maxX = -Infinity;
  let maxZ = -Infinity;
  for (const triangle of triangles) {
    for (const point of triangle) {
      if (point.x < minX) minX = point.x;
      if (point.z < minZ) minZ = point.z;
      if (point.x > maxX) maxX = point.x;
      if (point.z > maxZ) maxZ = point.z;
    }
  }
  const columns = Math.max(1, Math.ceil((maxX - minX) / cell));
  const rows = Math.max(1, Math.ceil((maxZ - minZ) / cell));
  const walk = [];
  for (let row = 0; row < rows; row += 1) {
    walk.push(new Array(columns).fill(false));
    for (let column = 0; column < columns; column += 1) {
      const x = minX + (column + 0.5) * cell;
      const z = minZ + (row + 0.5) * cell;
      for (const triangle of triangles) {
        const ab = [triangle[1].x - triangle[0].x, triangle[1].y - triangle[0].y, triangle[1].z - triangle[0].z];
        const ac = [triangle[2].x - triangle[0].x, triangle[2].y - triangle[0].y, triangle[2].z - triangle[0].z];
        const nx = ab[1] * ac[2] - ab[2] * ac[1];
        let ny = ab[2] * ac[0] - ab[0] * ac[2];
        const nz = ab[0] * ac[1] - ab[1] * ac[0];
        const length = Math.hypot(nx, ny, nz) || 1;
        if (ny < 0) ny = -ny;
        if (ny / length < minNormal) continue;
        if (!pointInTriangle(x, z, triangle)) continue;
        walk[row][column] = { x, y: triangleHeight(x, z, triangle), z };
        break;
      }
    }
  }
  const reach = Math.ceil(radius / cell);
  const open = walk.map((row) => row.slice());
  for (let row = 0; row < rows; row += 1) {
    for (let column = 0; column < columns; column += 1) {
      if (!walk[row][column]) continue;
      let blocked = false;
      for (let dz = -reach; dz <= reach && !blocked; dz += 1) {
        for (let dx = -reach; dx <= reach; dx += 1) {
          if (dx * dx + dz * dz > reach * reach) continue;
          const nearRow = row + dz;
          const nearColumn = column + dx;
          if (nearRow < 0 || nearColumn < 0 || nearRow >= rows || nearColumn >= columns || !walk[nearRow][nearColumn]) {
            blocked = true;
            break;
          }
        }
      }
      if (blocked) open[row][column] = false;
    }
  }
  const polygons = [];
  const indexOf = new Map();
  for (let row = 0; row < rows; row += 1) {
    for (let column = 0; column < columns; column += 1) {
      const point = open[row][column];
      if (!point) continue;
      indexOf.set(`${column},${row}`, polygons.length);
      polygons.push({
        indices: [polygons.length],
        center: point,
        neighbors: [],
        column,
        row,
        blocked: false,
      });
    }
  }
  for (const polygon of polygons) {
    for (const dir of [[1, 0], [-1, 0], [0, 1], [0, -1]]) {
      const next = indexOf.get(`${polygon.column + dir[0]},${polygon.row + dir[1]}`);
      if (next !== undefined) polygon.neighbors.push(next);
    }
  }
  return { cell, radius, polygons };
}

function nearestPolygon(nav, point) {
  let best = null;
  let bestDistance = Infinity;
  for (const polygon of nav.polygons) {
    if (polygon.blocked) continue;
    const distance = Math.hypot(polygon.center.x - point.x, polygon.center.z - point.z);
    if (distance < bestDistance) {
      best = polygon;
      bestDistance = distance;
    }
  }
  if (best === null || bestDistance > nav.cell * 2) return null;
  return best;
}

function navQuery(nav, from, to) {
  const start = nearestPolygon(nav, from);
  const goal = nearestPolygon(nav, to);
  if (start === null || goal === null) return null;
  const open = [{ index: nav.polygons.indexOf(start), g: 0, f: 0 }];
  const came = new Map();
  const cost = new Map([[nav.polygons.indexOf(start), 0]]);
  const seen = new Set();
  const goalIndex = nav.polygons.indexOf(goal);
  while (open.length > 0) {
    open.sort((left, right) => left.f - right.f);
    const current = open.shift();
    if (seen.has(current.index)) continue;
    seen.add(current.index);
    if (current.index === goalIndex) {
      const indexes = [];
      let walk = current.index;
      while (walk !== undefined) {
        indexes.push(walk);
        walk = came.get(walk);
      }
      indexes.reverse();
      return indexes.map((index) => ({ ...nav.polygons[index].center }));
    }
    const polygon = nav.polygons[current.index];
    for (const next of polygon.neighbors) {
      if (nav.polygons[next].blocked || seen.has(next)) continue;
      const step = Math.hypot(
        nav.polygons[next].center.x - polygon.center.x,
        nav.polygons[next].center.z - polygon.center.z,
      );
      const g = current.g + step;
      const known = cost.get(next);
      if (known !== undefined && g >= known - 1e-9) continue;
      cost.set(next, g);
      came.set(next, current.index);
      const end = nav.polygons[goalIndex].center;
      open.push({
        index: next,
        g,
        f: g + Math.hypot(end.x - nav.polygons[next].center.x, end.z - nav.polygons[next].center.z),
      });
    }
  }
  return null;
}

let host = null;

function tilemapOf(world, id, label) {
  const node = host.nodeOrThrow(id, label);
  const tilemap = node.components.find((item) => item.type === "tilemap");
  if (tilemap === undefined) throw new Error(`Graphics object '${id}' has no tilemap.`);
  return tilemap;
}

function solidTiles(world, component) {
  const tileset = world.tilesets.get(component.tileset);
  const ids = [];
  if (tileset !== undefined) {
    for (const tile of tileset.tiles) {
      if (tile.solid) ids.push(tile.id);
    }
  }
  return ids;
}

function defineTileset(world, path, document) {
  host.requireObject(document, "a tileset must be an object.");
  const tiles = Array.isArray(document.tiles) ? document.tiles : [];
  const stored = {
    atlas: typeof document.atlas === "string" ? document.atlas : "",
    tiles: tiles.map((tile) => {
      host.requireObject(tile, "a tile must be an object.");
      return {
        id: host.finite(tile.id, "id"),
        frame: typeof tile.frame === "string" ? tile.frame : "",
        solid: tile.solid === true,
      };
    }),
  };
  world.tilesets.set(path, stored);
  return stored;
}

function tile(world, id, column, row) {
  const tilemap = tilemapOf(world, id, "tile");
  const index = tileCoord(tilemap.columns, tilemap.rows, column, row);
  return tilemap.data[index] || 0;
}

function setTile(world, id, column, row, value) {
  const tilemap = tilemapOf(world, id, "setTile");
  const index = tileCoord(tilemap.columns, tilemap.rows, column, row);
  const tile = host.finite(value, "tile");
  if (!Number.isInteger(tile)) throw new Error("tile must be an integer.");
  while (tilemap.data.length <= index) tilemap.data.push(0);
  tilemap.data[index] = tile;
}

function path(world, id, fromColumn, fromRow, toColumn, toRow) {
  const tilemap = tilemapOf(world, id, "path");
  const solids = new Set(solidTiles(world, tilemap));
  const blocked = new Set();
  for (let row = 0; row < tilemap.rows; row += 1) {
    for (let column = 0; column < tilemap.columns; column += 1) {
      const tile = tilemap.data[row * tilemap.columns + column] || 0;
      if (solids.has(tile)) blocked.add(`${column},${row}`);
    }
  }
  return gridPath(tilemap.columns, tilemap.rows, blocked, fromColumn, fromRow, toColumn, toRow);
}

function defineNavDoc(world, pathName, document) {
  if (typeof pathName !== "string" || pathName === "") throw new Error("Navmesh path must be a string.");
  const cell = host.finite(document.cell === undefined ? 0 : document.cell, "cell");
  const source = document.polygons === undefined ? [] : document.polygons;
  if (!Array.isArray(source)) throw new Error("polygons must be an array.");
  const polygons = source.map((poly, index) => {
    host.requireObject(poly, "a nav polygon must be an object.");
    host.requireObject(poly.center, "a nav polygon needs a center.");
    const neighbors = (poly.neighbors || []).map((value) => {
      const number = host.finite(value, "neighbor");
      if (!Number.isInteger(number) || number < 0 || number >= source.length) {
        throw new Error(`invalid neighbor at polygon ${index}.`);
      }
      return number;
    });
    return {
      center: { x: host.finite(poly.center.x === undefined ? 0 : poly.center.x, "x"),
        y: host.finite(poly.center.y === undefined ? 0 : poly.center.y, "y"),
        z: host.finite(poly.center.z === undefined ? 0 : poly.center.z, "z") },
      neighbors, blocked: poly.blocked === true,
    };
  });
  world.navs.set(pathName, { cell, polygons });
}

function defineNav(world, pathName, triangles, settings) {
  const nav = bakeNav(triangles, settings || {});
  world.navs.set(pathName, nav);
  return nav;
}

function navPath(world, pathName, from, to) {
  const nav = world.navs.get(pathName);
  if (nav === undefined) return null;
  return navQuery(nav, from, to);
}

function navBlock(world, pathName, x, z, radius) {
  const nav = world.navs.get(pathName);
  if (nav === undefined) return;
  for (const polygon of nav.polygons) {
    if (Math.hypot(polygon.center.x - x, polygon.center.z - z) <= radius) polygon.blocked = true;
  }
}

function navClear(world, pathName) {
  const nav = world.navs.get(pathName);
  if (nav === undefined) return;
  for (const polygon of nav.polygons) polygon.blocked = false;
}

function collectBoxes(world) {
  const boxes = [];
  for (const id of world.order) {
    const node = world.nodes.get(id);
    if (node.removing || !host.active(node)) continue;
    const tilemap = node.components.find((item) => item.type === "tilemap" && item.enabled !== false && item.collision === true);
    if (tilemap === undefined) continue;
    const pose = host.worldPose(node);
    for (const box of tileBoxes(tilemap, solidTiles(world, tilemap))) {
      boxes.push({ ...box, x: box.x + pose.x, y: box.y + pose.y });
    }
  }
  return boxes;
}

tilemapSim.bind = (value) => { host = value; };
tilemapSim.tileCoord = tileCoord;
tilemapSim.tileSprites = tileSprites;
tilemapSim.tileBoxes = tileBoxes;
tilemapSim.gridPath = gridPath;
tilemapSim.bakeNav = bakeNav;
tilemapSim.navQuery = navQuery;
tilemapSim.tile = tile;
tilemapSim.setTile = setTile;
tilemapSim.path = path;
tilemapSim.defineTileset = defineTileset;
tilemapSim.defineNavDoc = defineNavDoc;
tilemapSim.defineNav = defineNav;
tilemapSim.navPath = navPath;
tilemapSim.navBlock = navBlock;
tilemapSim.navClear = navClear;
tilemapSim.collectBoxes = collectBoxes;

export { tileCoord, tileSprites, tileBoxes, gridPath, bakeNav, navQuery };

var sudoku = new function() {
  var SIZE = 81;
  var puzzle = blank();
  var solution = null;
  var given = blank();
  var selected = -1;
  var conflicts = {};

  function blank() {
    var board = [];
    var i;
    for (i = 0; i < SIZE; i++) board[i] = 0;
    return board;
  }

  function shuffle(items) {
    var i, j, swap;
    for (i = items.length - 1; i > 0; i--) {
      j = Math.floor(Math.random() * (i + 1));
      swap = items[i];
      items[i] = items[j];
      items[j] = swap;
    }
    return items;
  }

  function rowOf(index) {
    return (index / 9) | 0;
  }

  function colOf(index) {
    return index % 9;
  }

  function boxOf(row, col) {
    return ((row / 3) | 0) * 3 + ((col / 3) | 0);
  }

  // Searching for a unique puzzle blocks the UI thread on Android.
  // A new game relabels one of these unique grids and shuffles rows
  // and columns inside their bands, which keeps the clue count.
  var EASY_SEEDS = [
    "004038901309020804050194000700810000590043008430006000005080002027001006183900000274638951319725864856194723762819435591243678438576219645387192927451386183962547",
    "036800150000700000870010009900350001082000593000900670007000840198204035603008002436829157219735468875416329964357281782641593351982674527193846198264735643578912",
    "370080052601320070209076030000800000002090080045003090426708910010000007003500240374189652681325479259476831967854123132697584845213796426738915518942367793561248",
    "009561000070048006046000001700030054003870902410005000835610749000009230000300005389561427571248396246793581792136854653874912418925673835612749167459238924387165",
    "000610003002058001841907000213009560080000107007001002038095700076100200005064000759612483362458971841937625213879564584326197697541832138295746476183259925764318",
    "010005080924000000080200704040050000001829040060340152400076900100902460796000020317495286924768531685213794243651879571829643869347152432576918158932467796184325",
    "050000000100206890308005600000021060004860013801090002579640301006000409403070006652984137147236895398715624735421968924867513861593742579642381216358479483179256",
    "107609000950308107430001000091025306075000090042003010000102080500030260080060001127659438956348127438271659891725346375416892642983715764192583519837264283564971",
  ];
  var MEDIUM_SEEDS = [
    "041000007002460350070890000000008000086500000037040600005026030028000010300100704641352897892467351573891462954618273286573149137249685415726938728934516369185724",
    "230004070009008102001205006003007000000009600908040005080500900020000800605403200236914578759638142841275396513867429472359681968142735387521964124796853695483217",
    "050002100000001058904000306300100860400008000020530409000010007200000015790005080857362194632941758914857326375194862469278531128536479583619247246783915791425683",
    "800907000000000507050200000010005948405300000002400010500102060000003000364090251841957632236814597957236184713625948495381726682479315579142863128563479364798251",
    "000001000000650300208300009072090010014000003080030275003020400007408902000003007935281746741659328268347159372596814514872693689134275893725461157468932426913587",
    "102806000040900000000000107900005018060100072000027903430009080870050009000000640192876354745931826683542197927365418364198572518427963436219785871654239259783641",
    "069002010007000030030070568014000025903200400500710090600000380000000002200180000869532714457861239132479568714398625983256471526714893641925387398647152275183946",
    "503029000080500000000100000035000718008410009000000364907001600350040907000090100543629871186574293792138456435962718678413529219857364927381645351246987864795132",
  ];
  var HARD_SEEDS = [
    "000470510010000000600000009000300720800000103150000000300004000000930006701200800938476512215893647647152389469318725872549163153627498326784951584931276791265834",
    "504008090010003000700000200380000005000870600000400000005006100900001407000000930564728391218963574793154268382619745149875623657432819475396182936281457821547936",
    "000790005679500200000000073004000020503008000000200007200003009850000001000060000382794615679531284415682973794316528523978146168245397247153869856429731931867452",
    "000060704100000080007000120501080000003000000000007300000006030008720050362004000835261794124975683697438125541389267973642518286157349759816432418723956362594871",
    "802000560000005230000040070080000609000001800500090100001300000900800000070402000892173564764985231315246978187534629439621857526798143241359786953867412678412395",
    "000000300628000000045000020000059000000120000003400001000005890100000003409302060971246385628537419345891726814759632567123948293468571732615894186974253459382167",
    "905000300400000097000000000003000500502004070000097030700000000050783000104020006925471368468352197317869425673218549592634871841597632789146253256783914134925786",
    "030702600028040030001000070000050000000400000056100400100300800409006005000200000935782614728641539641539278214953786397468152856127493162395847479816325583274961",
  ];

  function clueTarget() {
    var name = dom.getValue("difficulty");
    if (name === "Medium") return 30;
    if (name === "Hard") return 24;
    return 36;
  }

  function difficultyName() {
    var name = dom.getValue("difficulty");
    if (name === "Medium" || name === "Hard") return name;
    return "Easy";
  }

  function digitMap() {
    var map = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9];
    var i, j, swap;
    for (i = 9; i > 1; i--) {
      j = 1 + Math.floor(Math.random() * i);
      swap = map[i];
      map[i] = map[j];
      map[j] = swap;
    }
    return map;
  }

  function unitMap() {
    var bands = shuffle([0, 1, 2]);
    var map = [];
    var band, inner, offset;
    for (band = 0; band < 3; band++) {
      inner = shuffle([0, 1, 2]);
      for (offset = 0; offset < 3; offset++) {
        map[band * 3 + offset] = bands[band] * 3 + inner[offset];
      }
    }
    return map;
  }

  function morphSeed(seed) {
    var digits = digitMap();
    var rows = unitMap();
    var cols = unitMap();
    var transpose = Math.random() < 0.5;
    var nextPuzzle = blank();
    var nextSolution = blank();
    var nextGiven = [];
    var index, row, col, destRow, destCol, dest, value, i;
    for (i = 0; i < SIZE; i++) nextGiven[i] = false;
    for (row = 0; row < 9; row++) {
      for (col = 0; col < 9; col++) {
        index = row * 9 + col;
        destRow = rows[row];
        destCol = cols[col];
        dest = transpose ? destCol * 9 + destRow : destRow * 9 + destCol;
        value = seed.charCodeAt(SIZE + index) - 48;
        nextSolution[dest] = digits[value];
        value = seed.charCodeAt(index) - 48;
        if (value === 0) {
          nextPuzzle[dest] = 0;
          nextGiven[dest] = false;
        } else {
          nextPuzzle[dest] = digits[value];
          nextGiven[dest] = true;
        }
      }
    }
    return { puzzle: nextPuzzle, solution: nextSolution, given: nextGiven };
  }

  function generate() {
    var target, bank, seed, dealt, clues, i;
    target = clueTarget();
    if (target === 30) bank = MEDIUM_SEEDS;
    else if (target === 24) bank = HARD_SEEDS;
    else bank = EASY_SEEDS;
    seed = bank[Math.floor(Math.random() * bank.length)];
    dealt = morphSeed(seed);
    puzzle = dealt.puzzle;
    solution = dealt.solution;
    given = dealt.given;
    selected = -1;
    conflicts = {};
    clues = 0;
    for (i = 0; i < SIZE; i++) if (given[i]) clues++;
    return clues;
  }

  function cellId(index) {
    return "cell-" + rowOf(index) + "-" + colOf(index);
  }

  function parseCell(id) {
    var parts, row, col;
    if (!id || id.indexOf("cell-") !== 0) return -1;
    parts = id.split("-");
    if (parts.length !== 3) return -1;
    row = parseInt(parts[1], 10);
    col = parseInt(parts[2], 10);
    if (isNaN(row) || isNaN(col) || row < 0 || row > 8 || col < 0 || col > 8) return -1;
    return row * 9 + col;
  }

  function setMessage(text) {
    dom.setText("status-line", text);
  }

  function play(name) {
    if (typeof api !== "undefined" && api.sound && typeof api.sound.play === "function") {
      api.sound.play(name);
    }
  }

  function colorsFor(index) {
    var digit = puzzle[index];
    var selectedDigit = selected >= 0 ? puzzle[selected] : 0;
    var peer = false;
    var sameDigit = selectedDigit > 0 && digit === selectedDigit;
    if (selected >= 0 && index !== selected) {
      peer = rowOf(index) === rowOf(selected) ||
        colOf(index) === colOf(selected) ||
        boxOf(rowOf(index), colOf(index)) === boxOf(rowOf(selected), colOf(selected));
    }
    if (conflicts[index] === true && index === selected) {
      return { background: "#f4b4b4", foreground: "#6e1212" };
    }
    if (conflicts[index] === true) {
      return { background: "#f8d0d0", foreground: "#8d1d1d" };
    }
    if (index === selected) {
      return { background: "#d9e8f8", foreground: "#10243f" };
    }
    if (sameDigit) {
      return { background: "#e5f0c4", foreground: "#1a1a1a" };
    }
    if (peer) {
      return { background: "#f4f0e8", foreground: "#1a1a1a" };
    }
    if (given[index]) {
      return { background: "#e4ddd2", foreground: "#1a1a1a" };
    }
    if (digit !== 0) {
      return { background: "#fffefb", foreground: "#1d4e89" };
    }
    return { background: "#fffefb", foreground: "#1a1a1a" };
  }

  function labelFor(index) {
    var digit = puzzle[index];
    if (index === selected) {
      if (digit === 0) return "_";
      return "[" + digit + "]";
    }
    if (digit === 0) return " ";
    if (conflicts[index] === true) return digit + "*";
    if (given[index]) return String(digit);
    return "(" + digit + ")";
  }

  function paintIndex(index) {
    var colors;
    dom.setText(cellId(index), labelFor(index));
    if (typeof dom.setBackground === "function" && typeof dom.setForeground === "function") {
      colors = colorsFor(index);
      dom.setBackground(cellId(index), colors.background);
      dom.setForeground(cellId(index), colors.foreground);
    }
  }

  function paintAll() {
    var i;
    for (i = 0; i < SIZE; i++) paintIndex(i);
  }

  function refreshConflicts() {
    var marked = {};
    var count = 0;
    function mark(index) {
      if (marked[index] === true) return;
      marked[index] = true;
      count++;
    }
    function addUnit(indexes) {
      var map = {};
      var j, value, key;
      for (j = 0; j < indexes.length; j++) {
        value = puzzle[indexes[j]];
        if (value === 0) continue;
        key = String(value);
        if (!map[key]) map[key] = [];
        map[key].push(indexes[j]);
      }
      for (key in map) {
        if (map.hasOwnProperty(key) && map[key].length > 1) {
          for (j = 0; j < map[key].length; j++) mark(map[key][j]);
        }
      }
    }
    var row, col, boxRow, boxCol, indexes, rr, cc;
    for (row = 0; row < 9; row++) {
      indexes = [];
      for (col = 0; col < 9; col++) indexes.push(row * 9 + col);
      addUnit(indexes);
    }
    for (col = 0; col < 9; col++) {
      indexes = [];
      for (row = 0; row < 9; row++) indexes.push(row * 9 + col);
      addUnit(indexes);
    }
    for (boxRow = 0; boxRow < 3; boxRow++) {
      for (boxCol = 0; boxCol < 3; boxCol++) {
        indexes = [];
        for (rr = 0; rr < 3; rr++) {
          for (cc = 0; cc < 3; cc++) {
            indexes.push((boxRow * 3 + rr) * 9 + (boxCol * 3 + cc));
          }
        }
        addUnit(indexes);
      }
    }
    conflicts = marked;
    return count;
  }

  function isComplete() {
    var i;
    for (i = 0; i < SIZE; i++) {
      if (puzzle[i] === 0) return false;
    }
    return true;
  }

  function reportProgress() {
    var count = refreshConflicts();
    if (isComplete() && count === 0) setMessage("Solved.");
    else if (conflicts[selected] === true) setMessage("That number conflicts.");
    else setMessage("Keep going.");
    return count;
  }

  this.newGame = function() {
    var clues = generate();
    if (clues < 0) {
      setMessage("Could not build a puzzle. Try New game again.");
      play("denied");
      return;
    }
    paintAll();
    setMessage(difficultyName() + " puzzle, " + clues + " clues.");
    play("new");
  };

  this.selectCell = function(ev) {
    var index;
    if (!ev || !ev.targetId) return;
    index = parseCell(ev.targetId);
    if (index < 0) return;
    selected = index;
    paintAll();
    if (given[index]) {
      setMessage("That number is given.");
      play("denied");
      return;
    }
    setMessage("Enter a number, or Clear.");
    play("tap");
  };

  this.place = function(digit) {
    var count;
    digit = parseInt(digit, 10);
    if (selected < 0) {
      setMessage("Select a cell.");
      play("denied");
      return;
    }
    if (given[selected]) {
      setMessage("That number is given.");
      paintAll();
      play("denied");
      return;
    }
    if (isNaN(digit) || digit < 1 || digit > 9) return;
    puzzle[selected] = digit;
    count = reportProgress();
    paintAll();
    if (isComplete() && count === 0) play("solved");
    else if (conflicts[selected] === true) play("conflict");
    else play("place");
  };

  this.clearCell = function() {
    if (selected < 0) {
      setMessage("Select a cell.");
      play("denied");
      return;
    }
    if (given[selected]) {
      setMessage("That number is given.");
      paintAll();
      play("denied");
      return;
    }
    puzzle[selected] = 0;
    reportProgress();
    paintAll();
    if (!isComplete()) setMessage("Cleared.");
    play("clear");
  };

  this.check = function() {
    var count = refreshConflicts();
    paintAll();
    if (isComplete() && count === 0) {
      setMessage("Solved.");
      play("solved");
    } else if (count === 0) {
      setMessage("No conflicts so far.");
      play("tap");
    } else {
      setMessage(count + " cells conflict.");
      play("conflict");
    }
  };

  this.solve = function() {
    var i;
    if (!solution) {
      setMessage("Start a game first.");
      play("denied");
      return;
    }
    for (i = 0; i < SIZE; i++) puzzle[i] = solution[i];
    selected = -1;
    conflicts = {};
    paintAll();
    setMessage("Solved.");
    play("solved");
  };

  function moveSelection(rowStep, colStep) {
    var row, col;
    if (selected < 0) {
      selected = 0;
    } else {
      row = rowOf(selected);
      col = colOf(selected);
      row = (row + rowStep + 9) % 9;
      col = (col + colStep + 9) % 9;
      selected = row * 9 + col;
    }
    paintAll();
    if (given[selected]) {
      setMessage("That number is given.");
      play("denied");
    } else {
      setMessage("Enter a number, or Clear.");
      play("tap");
    }
  }

  this.onKey = function(event) {
    var key, digit;
    if (!event || event.type !== "key") return false;
    key = event.key;
    if (key === "Escape") {
      if (selected < 0) return false;
      selected = -1;
      paintAll();
      setMessage("Select a cell.");
      return true;
    }
    if (key === "ArrowLeft") {
      moveSelection(0, -1);
      return true;
    }
    if (key === "ArrowRight") {
      moveSelection(0, 1);
      return true;
    }
    if (key === "ArrowUp") {
      moveSelection(-1, 0);
      return true;
    }
    if (key === "ArrowDown") {
      moveSelection(1, 0);
      return true;
    }
    if (key === "Backspace" || key === "Delete" || key === "0") {
      sudoku.clearCell();
      return true;
    }
    digit = parseInt(key, 10);
    if (!isNaN(digit) && digit >= 1 && digit <= 9) {
      sudoku.place(digit);
      return true;
    }
    return false;
  };
};

if (typeof api !== "undefined" && typeof api.onReady === "function") {
  api.onReady(function() {
    sudoku.newGame();
  });
}

if (typeof api !== "undefined" && typeof api.onKey === "function") {
  api.onKey(function(event) {
    return sudoku.onKey(event);
  });
}

const want = process.argv[2], n = 1000000;
let all, result = 0;

if (want === 'ints') {
  all = [];
  for (let i = 0; i < n; i++) all.push(i);
  result = all.length;
} else if (want === 'texts') {
  all = [];
  for (let i = 0; i < n; i++) all.push(`u${i}`);
  result = all.length;
} else if (want === 'users') {
  all = [];
  for (let i = 0; i < n; i++) all.push({ name: `u${i}`, mail: `u${i}@mail.example`, age: 3, admin: false });
  result = all.length;
} else if (want === 'map') {
  all = new Map();
  for (let i = 0; i < n; i++) all.set(i * 7, i);
  result = all.size;
} else if (want === 'textmap') {
  all = new Map();
  for (let i = 0; i < n; i++) all.set(`u${i}`, i);
  result = all.size;
} else if (want === 'set') {
  all = new Set();
  for (let i = 0; i < n; i++) all.add(i);
  result = all.size;
} else if (want === 'smallmaps') {
  all = [];
  for (let i = 0; i < n / 5; i++) all.push(new Map([['a', i], ['b', i]]));
  result = all.length;
} else if (want === 'boxes') {
  all = [];
  for (let i = 0; i < n; i++) all.push({ value: i });
  result = all.length;
} else if (want === 'file') {
  for (const line of require('fs').readFileSync(process.argv[3], 'utf8').split('\n')) result += line.length;
}
console.log(result);

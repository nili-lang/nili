// the search box: names has [name, what it is, where] for everything in the package
const box = document.querySelector("input"), found = document.querySelector("#found");
box.addEventListener("input", () => {
  const word = box.value.trim().toLowerCase();
  const hits = word ? names.filter(([name]) => name.toLowerCase().includes(word)) : [];
  // those that begin with it come first
  hits.sort((a, b) => a[0].toLowerCase().indexOf(word) - b[0].toLowerCase().indexOf(word) || a[0].length - b[0].length);
  found.replaceChildren(...hits.slice(0, 30).map(([name, kind, where]) => {
    const row = document.createElement("li"), link = document.createElement("a"), what = document.createElement("small");
    link.href = where;
    link.textContent = name + " ";
    what.textContent = kind;
    link.append(what);
    row.append(link);
    return row;
  }));
  if (word && !hits.length) found.textContent = "nothing has that in its name";
});
box.addEventListener("keydown", (e) => {
  if (e.key === "Enter") found.querySelector("a")?.click();
});

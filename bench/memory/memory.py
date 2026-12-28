import sys


class User:
    __slots__ = ('name', 'mail', 'age', 'admin')

    def __init__(self, name, mail, age, admin):
        self.name, self.mail, self.age, self.admin = name, mail, age, admin


def main(want, n=1000000):
    if want == 'file':
        with open(sys.argv[2], encoding='utf-8') as file:
            return sum(len(line) for line in file.read().split('\n'))
    if want in ('map', 'textmap'):
        all = {}
        for i in range(n):
            all[i * 7 if want == 'map' else f'u{i}'] = i
    elif want == 'set':
        all = set()
        for i in range(n):
            all.add(i)
    else:
        all = []
        for i in range(n // 5 if want == 'smallmaps' else n):
            if want == 'ints':
                all.append(i)
            elif want == 'texts':
                all.append(f'u{i}')
            elif want == 'users':
                all.append(User(f'u{i}', f'u{i}@mail.example', 3, False))
            elif want == 'smallmaps':
                all.append({'a': i, 'b': i})
            elif want == 'boxes':
                all.append([i])
    return len(all)


print(main(sys.argv[1]))

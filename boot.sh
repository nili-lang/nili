#!/bin/sh
# the nili compiler is written in nili, so building it takes a nili that already runs. this fetches the released
# one named here into build/boot and checks its sha256.
# every release moves this one to it
version=0.7.6
name=nili-v$version
case "$(uname -s)-$(uname -m)" in
    Linux-x86_64) base=$name-linux-x86_64; file=$base.tar.gz; sum=262179f9d5c9f37ee5f5bba830fe6b8a7ec048ba610c722f394550a518f23a51 ;;
    Linux-aarch64) base=$name-linux-arm64; file=$base.tar.gz; sum=bb47bba710b0f3f14baa85ac64212e2f834907f5557db4626fd35d450b2f9c6b ;;
    Darwin-arm64) base=$name-macos-arm64; file=$base.tar.gz; sum=3dc7503ebe598482aa1db0765e8ea8ae37f6e10f52e6c9d0f92ec76b334090a6 ;;
    *_NT-*-x86_64) base=$name-windows-x86_64; file=$base.zip; sum=f84d84846ca6fe6d96113cd614a61d1f16cf5d4381e472b99b85cd99a6e33cdb ;;
    *)
        echo "there is no nili $version release for this system to start from. build one from the v0.3.0 tag, which" >&2
        echo "still has a compiler in c, build each tag after it with the one before up to v$version, and pass it:" >&2
        echo "make NILI=/path/to/nili" >&2
        exit 1 ;;
esac

dir=build/boot
mkdir -p $dir
curl -fsSL --retry 3 -o "$dir/$file" "https://github.com/nili-lang/nili/releases/download/v$version/$file" || {
    echo "cannot download $file. with a nili at hand: make NILI=/path/to/nili" >&2
    exit 1
}
if command -v sha256sum > /dev/null; then
    got=$(sha256sum < "$dir/$file")
else
    got=$(shasum -a 256 < "$dir/$file")
fi
if [ "${got%% *}" != "$sum" ]; then
    echo "$file is not the file that was released, its sha256 is ${got%% *}" >&2
    rm "$dir/$file"
    exit 1
fi
case $file in
    *.zip) unzip -qo "$dir/$file" -d $dir ;;
    *) tar xzf "$dir/$file" -C $dir ;;
esac
mv -f "$dir/$base"/nili* $dir/

#!/bin/sh
# the nili compiler is written in nili, so building it takes a nili that already runs. this fetches the released
# one named here into build/boot and checks its sha256.
# every release moves this one to it
version=0.8.0
name=nili-v$version
case "$(uname -s)-$(uname -m)" in
    Linux-x86_64) base=$name-linux-x86_64; file=$base.tar.gz; sum=5784c7f0a4b2bda938271da1a67dadcac68e454600de06234f16712f77099cba ;;
    Linux-aarch64) base=$name-linux-arm64; file=$base.tar.gz; sum=48cb3e77ddfae4779b7c94ce2ac805c3c787abe5ae55ef7f0e64a878e2ffcc17 ;;
    Darwin-arm64) base=$name-macos-arm64; file=$base.tar.gz; sum=0200fdeaf24f36cd6bbc2c06b1fcb9885d43397b57683539ffd1fd4380275e49 ;;
    *_NT-*-x86_64) base=$name-windows-x86_64; file=$base.zip; sum=017d4c884c868efdaf4d29ea920cea5a98483ab3609113ed8be4fc4530d4433c ;;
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

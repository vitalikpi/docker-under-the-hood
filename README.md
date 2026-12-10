> DISCLAIMER: Men at work. The code is absolute mess, the article is full of typos and may contain incorrect information.

# Build your own Docker

Docker is almost 13 years old. It's no longer a hype tech. It became a boring tech you see daily.

As someone coming from Microsoft tech stack it was always a bit of magic to me. It's not a virtual machine but at the same time it has all the attributes of one: isolated environment and networking.

I used docker for almost a decade now. But almost never bothered popping up the hood and looking what's there. With CodeCrafters subscription though I had to. I could not stand a short challenge that would teach me basics.

This article is my reflection on what docker is, and what it is not. If you're a Linux pro - you likely will not find anything new here. But if you're a Windows veteran or a Linux novice you'll find a couple of ideas useful.

# A bit of history

Docker is a byproduct of another business - dotCloud Inc. Folks who built it aimed at a different thing - something similar to Heroku. But they found demand in a containerization technology they built dotCloud upon. So they spun up a Docker Inc. and moved to Bay Area. 

# Is docker one of a kind?
It is not. Docker is not one of its kind. Just take a look at https://en.wikipedia.org/wiki/OS-level_virtualization and sort by start of development. You'll find `chroot`, FreeBSD jail, LXC - those are just ones I heard about. But what made Docker unique and led it to become a de facto standard technology? It's community, and a simple idea of a Docker file a repeatable way of building an artifact and Docker Hub - a way to share your artifacts. Think about open-source software, it became a thing in 1980 but really took off with GitHub. Same thing with Docker - it was possible to isolate application before Docker, but docker made it easy and built a community around it.

# So is it a Virtual Machine?
It is not. It's simply your process running on a Linux machine, packed with dependencies into something called an image.

The process is isolated from the host OS and "thinks" it runs just as a usual process.

# What we do here?
To be precise - we are developing a toy runtime similar to Docker's runtime. By no means can it be a single thing to accomplish. But it's a core.

# Step 1. Grab tools for your toolbelt

Here I'll use `C` without `++`s. Why so? It's because we are going to touch Linux primitives. And the best way to do it is to do without any frameworks in the way. After all we don't want to learn another framework - we better understand the basics, then any framework you'll see will be an easy thing to crack.

Of course `C` has some costs. Memory management is not free, there are "landmines" everywhere - write past an array and no one will tell you up until you spent 2 hours figuring out why something on the stack has a weird value. But do not let `C` scare you - it's not that bad. As for pointers - just accept the reality that you have access to any piece of memory as if it is an array. And pointer is simply an index of that array.

Couple of the things I'll use here to avoid doing something unnecessary - `libcurl` and `cJSON`. `libcurl` is an engine of `curl` - to talk to DockerHub servers via HTTP. And `cJSON` to parse that pesky `JSON`.

Without further due, let's build it. One step at a time.

## Syscalls 

If you spent your life on Windows, or only programmed under frameworks like Spring Boot, FastAPI or Laravel and never touched Linux we need to set the ground (BTW that's my description - so don't take it as an offense).

Since we decided to speak to the OS directly we need to know the way. And the way to do it is called a syscall (a system call).

Every time you open a file, socket or create a process you are using syscalls.

Examples of syscalls we'll perform here are `unshare`, `fork`, `chroot`, `chmod`. For you the developer it will simply look like a function call.

To learn more you can type:
```bash
man 2 unshare
```

There you'll see a reason for choosing `C` - all the examples are `C` examples. So you don't need to understand someone else's abstraction wrapping `unshare`, `open` and instead you're speaking the abstraction that the OS is providing to you. Kinda like a framework, but the lowest possible level for application developer (yeah yeah, I know you can write Assembly, but you'll still use syscall mechanism).

## Fork ⑂

Yeah `fork`. The famous UNIX way for parallel work.

If you are like me - chances are you never touched this relic and only did threads and asyncs.

So how fork is different? - In short, it's a clone of the caller process. Yeah. I feel your question here - "if it's a clone - why in the world do I need two identical processes running?".

It's actually a trick. When you call `fork` both processes continue from the same place in code. But the parent process gets pid (process id) of a child and the child gets `0`.

![fork-debug.svg](assets/fork-debug.svg)

So when you fork, one process ends in branch of `if` and another is `else`. I guess you can see how we can use it to do parallel work. I know it's weird, but you'll get over it.

But wait for it there is more weirdness incoming - `exec`

## Exec

Okay I warned you my friend. You can replace a current running process with another program. But why? This is a way to spin up another program! You fork it, the child branch replaces program and from there.

![fork-exec.svg](assets/fork-exec.svg)

# waitpid

Wait, wait, wait! In the parent we have to wait for the child to complete. I mean we don't have to, but it's useful to wait for the child to complete in some cases. For example, you want to run a program like `tar`, wait until it completes and move on. That's exactly what wait does. And of course it comes with some costs. The child can be killed, get paused or crash. And we should gracefully handle all those cases.

## More syscalls

We'll use even more syscalls - `fopen`, `chroot`, `chdir`, `unshare`. But those are not that weird and we will cover them along the way.

## More tools

libcurl and cJSON. Yeah, it's kinda like using a framework. But think about this - doing an HTTP call is not a trivial thing (see httpz code - it's a minimal http server), parsing JSON is not a cakewalk too. So let's use a couple of external tools here.

# Step 2. Spin a child process

Remember that docker is not a virtual machine?

Let me drag that curtain for you. It's a simple process! And you can launch it using tools in our tool box.

TODO: illustration or code

# Step 3. Container

In Docker container looks like a separate OS. With its own filesystem. That's what `chroot` system call does. It's a system call that changes a root directory of a process to some other directory. It's useful for us because we can create a directory that will contain our process. And that's a container! In BSD it's called jail, but the goal is the same - isolate file system and make the process think that it has its own root directory. Of course the process should be inside of that directory.

TODO: illustration

# Step 4. Process and user isolation

Now our process runs in its own container directory if it runs `ps` it will get a list of processes of the host. It will be able to send signals to those processes and be a guest with too many privileges. Let's make that guest obey our rules. And our rules are simple - you don't touch the surroundings and play inside your container.

Also, wouldn't it be cool if our process thinks it's running under superuser?

Both of these can be achieved with the `unshare(CLONE_NEWUSER | CLONE_NEWPID)` system call.

As you can see - by doing it you are saying goodbye to the user who started parent process. And asking OS to give you a new process space. Think about a teenager leaving for a big life. `unshare` is parent kissing goodbye, and `chdir+chroot` is a teenager actually hauling boxes out on their own.

From here your child process is on its own - they have their life: their own root directory (empty for now), their process space - whatever they start it will belong to them. But does it all come together into something like Docker? We can clone our process and replace it with some other code, duh!

# Insight

I think this is a core insight that Docker team had. There are many different applications, websites, http services, ntp servers, only God knows what else people are running on the computers. Now each of them has their own dependencies. Some are statically compiled, some expect curl dynamic library in the path, not any curl but specific version and maybe built with libssl. If you are a .NET or Windows programmer you probably recognize this - it's something called [DLL Hell](https://en.wikipedia.org/wiki/DLL_hell). Here is the insight: 

> what if instead of carefully managing all the dependencies we simply copy a whole OS user space (all the utilities, binaries, etc.)?

Why is it even possible? Isn't the OS a whole? Turns out with Linux it's not - there is a kernel, Linus' promise not to break userspace, and a userspace. Ubuntu has its own user space, Arch - its own, etc. So you can have one kernel but multiple different userspaces. Which means - one physical computer, with Linux but with multiple applications running under different user spaces and with different dependencies. All isolated of each other, thinking they are single tenants. No need to manage Virtual Machines. There is no VM overhead. Isn't it beautiful?

At the same time Docker team wasn't a single team who came to this insight. What they did is one more step forward - removal of friction. Most of these syscalls were available well before Docker arrived. But you had to be a nerd to be able to use them. In addition to runtime they invented a way to declaratively say what it is that you want to run on (the userspace), be it alpine, ubuntu or anything else. Build your own images and push and pull them just like git commits.

We effectively have a toy runtime to run applications, but we don't have the userspace to pull. Fortunately Docker Hub already exists and we can simply pull them. Let's do it!

# Step 5. Authentication dance

DockerHub allows anonymous access, but you still have to grab that bearer token. Let's do it really quick:

```bash
curl "https://auth.docker.io/token?service=registry.docker.io&scope=repository:library/busybox:pull"
```

You'll get something like this
```JSON
{
  "token":"eyJhb...",
  "access_token":"eyJhb...",
  "expires_in":300,
  "issued_at":"2026-11-29T13:40:58.253326839Z"
}
```

If you did any development in the last 10 years - you know what to do. If you did not - treat the value in `token` field as your ticket to do things. It expires after some time. So come back and get a new one if you see 401 for no good reason. 

# Step 6. Manifests, manifest, image

You can't simply put the image on the Internet. Docker works on multiple architectures. So there must be a way to grab a different image for Intel and for Apple Silicon. So there must be some kind of manifest telling us where to find an image that fits our hardware.

Let's actually try to inspect an image manifest.

```bash
curl -H "Authorization: Bearer $TOKEN" -H "Accept: application/vnd.docker.distribution.manifest.v2+json" "https://registry.hub.docker.com/v2/library/busybox/manifests/latest" -o manifests.json
```

```json
{
  "manifests": [
    {
      "annotations": {
        "com.docker.official-images.bashbrew.arch": "amd64",
        "org.opencontainers.image.base.name": "scratch",
        "org.opencontainers.image.created": "2026-09-08T23:04:09Z",
        "org.opencontainers.image.revision": "066dbf90090ab2dbb905310fac2fa10ea39a7ba6",
        "org.opencontainers.image.source": "https://github.com/docker-library/busybox.git",
        "org.opencontainers.image.url": "https://hub.docker.com/_/busybox",
        "org.opencontainers.image.version": "1.38.0-glibc"
      },
      "digest": "sha256:f97baa533a26513c453a362be331a43eb60214302f449c16571b23cea141dce4",
      "mediaType": "application/vnd.oci.image.manifest.v1+json",
      "platform": {
        "architecture": "amd64",
        "os": "linux"
      },
      "size": 610
    },
    ...
  ],
  "mediaType": "application/vnd.oci.image.index.v1+json",
  "schemaVersion": 2
}
```
Hm, it's not a manifest. It's more of a manifest of manifests. Let's choose one of those array values and pay attention to `platform` and `digest`. Looks like there are a lot of different images, for multiple OSes and architectures. Let's pick one that works for us Linux+amd64. And try to fetch it from the same endpoint.

```bash
curl -L -H "Authorization: Bearer $TOKEN"  "https://registry.hub.docker.com/v2/library/busybox/blobs/$DIGEST"
```

This time there is something interesting - `layers`. It's only one of them. Let's try to grab it:

```curl -L -H "Authorization: Bearer $TOKEN"  "https://registry.hub.docker.com/v2/library/busybox/blobs/$BLOB_DIGEST" -o layer.tar

```

As you may see - it's a simple tar archive. Unpack it and you'll see something that looks like a userspace of a Linux distro:

```bash
cat blob.tar | tar -xz -C "root"
cd root
ls -la
```

TODO: show how it looks

If you ever touched a unix-like system you can easily recognize it - it's a set of user tools and utilities.

Here we are. We have an archive that contains all of the dependencies. All we need now is put it into our new container root, copy our program, fork and exec.

# Step 7. Talk to docker DockerHub from mydocker

Here I started to regret choosing `C` but it turned out to be not that bad. Code is a bit verbose, but all the heavy lifting is done by `libcurl` and `cJSON`.

There are no hidden currents - it's straight replication of what we've done manually on a previous step.

If you are really curious:
1. [http.h](app/http.h) - has basic abstraction to get the response in memory or in file
2. [hub.h](app/hub.h) - has all the DockerHub-specific parsing
3. [main.c](app/main.c) - shelling out to unpack tar

One thing worth attention is "shelling out". I use the same `fork+exec` mechanism to use external application `tar` to unpack layer. Isn't it cool?

# Step 8. Putting everything together

By now we have all the components:
1. Download image
2. Unpack it to a temp directory
3. unshare
4. Fork+exec

And that's exactly what you see in [main.c](app/main.c)

# Summary

We've taken a few tools, built a simple runtime that downloads a docker image, unpacks it and runs it in an isolated environment.

Of course Docker is much larger. Things that were deliberately skipped for brevity are pivot_root, networking, copy-on-write file system and many other things. What's next? I encourage you to lurk for more materials:

1. 
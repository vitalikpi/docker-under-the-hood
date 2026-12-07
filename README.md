> DISCLAIMER: Men at work. The code is absolute mess, the article is full of typos and may contain incorrect information.

# Build your own Docker

Docker is almost 13 years. It no longer a hype tech. It became a boring tech you see daily.

As someone coming from Microsoft tech stack it was always a bit of magic to me. It's not a virtual machine but at the same time it has all the attributes of one: isolated environment and networking.

I used docker for almost a decade now. But almost never bothered popping up the hood and looking what's there. With CodeCrafters subscription though I had to. I could not stand a short challange that would teach me basics.

This article is my reflection on what doecker is, and what it is not. If you a Linux pro - you likely will not find anything new here. But If you a Windows veteran or a Linux novice you'll find a couple of ideas useful.

# A bit of history

Docker is a byproduct of another business - dotCloud Inc. Folks who built it aimed at different thing - something similar to Heroku. But they found demand in a containerization technology they built dotCloud upon. SO they spun up a Docker Inc. and moved to Bay Area. 

# Is docker one of a kind?
It is not. Docker is not of of it's kind. Just take a look at https://en.wikipedia.org/wiki/OS-level_virtualization and sort by start of development. You'll find `chroot`, FreeBSD jail, LXC - those are just ones I heard about. But what made Docker unique and lead it to become a defacto standard technology? It's community, and a simple idea of a Docker file a repeatable way of building an artifact and Docker Hub - a way to share your artifacts. Think about open-source software, it became a thing in 1980 but really took off with GitHub. Same thing with Docker - it was possible to isolate application before Docker, but docker made it easy and built a community around it.

# So is it a Virtual Machine?
It is not. It's simply your process running on a Linux machine, packed with dependencies into something called a image.

The process is isolated from the host OS and "thinks" it runs just as a usual process.

# What we do here?
To be precise - we are developing a toy runtime similar tp Docker's runtime. By no mean it can a be single thing to accomplish. But it's a core.

# Step 1. Grab tools for your toolbelt

Here I'll use `C` without `++`s. Why so? It's because we are going to touch Linux primitives. And the best way to do it is to do without any frameworks in the way. After all we don't want to learn another framework - we better understand the basics, then any framework you'll see will be an easy thing to crack.

Of course `C` has some costs. Memory management is not free, there are "landmines" everywhere - write past an array and no one will tell you up until you spent 2 hours figuring out why something on the stack has a weird value. But do not let `C` scare you - it's not that bad. As for pointers - just accept the reality that you have access to any piece of memory as if it is an array. And pointer is simply a index of that array.

Couple of the things I'll use here to avoid doing something unnecessary - `libcurl` and `cJSON`. `libcurl` is an engine of `curl` - to talk to DockerHub servers via HTTP. And `cJSON` to parse that pesky `JSON`.

Without further due, let's build it. One step at a time.

## Syscalls 

If you spent you life on Windows, or only programmed under frameworks like Spring Boot, FastAPI or Laravel and never touched Linux we need to set the ground (BTW that's my description - so don't take it as an offense).

Since we decided to speak to the OS directly we need to know the way. And the way to do is called syscall  (a system call).

Every time you open a file, socket or create a process you are using syscalls.

Examples of syscalls we'll perform here are `unshare`, `fork`, `chroot`, `chmod`. For you the developer it will simply look like a function call.

To learn more you can type:
```bash
man 2 unshare
```

There you'll see a reason for choosing `C` - all the examples are `C` examples. So you don't need to understand someone else abstraction wrapping `unshare`, `open` and instead you're speaking the abstraction that OS providing to you. Kinda like a framework, but the lowest possible level for application developer (yeah yeah, I know you can write Assembly, but you'll still use syscall mechanism).

## Fork ⑂

Yeah `fork`. The famous UNIX way for parallel work.

If you are like me - chances are you never touched this relic and only did threads and asyncs.

So how fork is different? - In Short it's a clone of the caller process. Yeah. I feel your question here - "if it's a clone - why in the world i need two identical processes running?".

It's actually a trick. When you call `fork` both processes continue from the same place in code. But the parent process gets pid (process id) of a child and the child gets `0`.

![fork-debug.svg](assets/fork-debug.svg)

So when you fork, one process ends in branch of `if` and another is `else`. I guess you can see how we can use it to do parallel work. I know it's weird. but you'll get over it.

But wait for it there is more weirdness incoming - `exec`

## Exec

Okay I warned you my friend. You can replace a current running process with another program. But why? This is a way to sping up another program! You fork it, the child branch replaces program and from there.

![fork-exec.svg](assets/fork-exec.svg)

# waitpid

Wait, wait, wait! In the parent we have to wait for the child to complete. I mean we don't have but it's useful to wait for the child to complete in some cases. For example, you want to run a program like `tar`, wait until it completes and move on. That's exactly what wait does. And of course it comes with some costs. The child can be killed, get paused or  crash. And we should gracefully handle all those cases.

## More syscalls

We'll use even more syscalls - `fopen`, `chroot`, `chdir`, `unshare`. But those are not that weird and we will cover them along the way.

## More tools

libcurl and cJSON. Yeah, it's kinda like using a framework. But think about this - doing an HTTP call is not a trivial thing (see httpz code - it's a minical http server), parsing JSON is not a cakewalk too. So let's use a couple of external tools here.

# Step 2. Spin a child process

Remember that docker is not a virtual machine?

Let me drag that curtain for you. It's a simple process! And you can launch it using tools in our tool box.
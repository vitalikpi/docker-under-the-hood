#ifndef MYDOCKER_GUARD_H
#define MYDOCKER_GUARD_H

// Poor man's error handling. Starting to miss exceptions already...
#define GUARD(cond) if(!(cond)) { goto cleanup; }

#endif //MYDOCKER_GUARD_H

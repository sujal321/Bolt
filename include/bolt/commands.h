#ifndef BOLT_COMMANDS_H
#define BOLT_COMMANDS_H

/* Execute one subcommand. Each function returns a conventional process code. */
int command_init(int argc, char *argv[]);
int command_clean(int argc, char *argv[]);

#endif /* BOLT_COMMANDS_H */

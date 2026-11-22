// For the tests that import page modules: their imports have no file ending, as vite takes them. Node looks for .ts then, and a folder's index.ts.
import { register } from "node:module";

const hooks = `
export async function resolve(specifier, context, next) {
  if (specifier.startsWith(".") && !/\\.[a-z]+$/.test(specifier)) {
    try {
      return await next(specifier + ".ts", context);
    } catch {}
    try {
      return await next(specifier + "/index.ts", context);
    } catch {}
    try {
      return await next(specifier + ".tsx", context);
    } catch {}
  }
  return next(specifier, context);
}`;
register("data:text/javascript," + encodeURIComponent(hooks), import.meta.url);
// a component (.tsx) for the tests that render one: tsxLoader.mjs
register("./tsxLoader.mjs", import.meta.url);

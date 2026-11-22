// For the tests that render a component (offlineCheck.test.ts): node strips the types of .ts files, but it cannot read JSX, nor the few
// TypeScript forms that need more than stripping (a constructor's parameter property, components/menuCycle.ts). Those files are turned
// into plain JavaScript here with the TypeScript compiler of the page's devDependencies (the automatic JSX runtime, as vite does).
import ts from "typescript";

async function transpiled(url, context, next) {
  const { source } = await next(url, { ...context, format: "module" });
  const out = ts.transpileModule(String(source), {
    fileName: url,
    compilerOptions: { module: ts.ModuleKind.ESNext, target: ts.ScriptTarget.ES2022, jsx: ts.JsxEmit.ReactJSX, verbatimModuleSyntax: false }
  });
  return { format: "module", source: out.outputText, shortCircuit: true };
}

// a constructor parameter with an access word: node's type stripping refuses it
const PARAMETER_PROPERTY = /constructor\s*\([^)]*\b(private|public|protected|readonly)\s/;

export async function load(url, context, next) {
  if (url.endsWith(".tsx")) return transpiled(url, context, next);
  const loaded = await next(url, context);
  if (url.endsWith(".ts") && url.startsWith("file:") && !url.includes("/node_modules/") && PARAMETER_PROPERTY.test(String(loaded.source ?? "")))
    return transpiled(url, context, next);
  return loaded;
}
